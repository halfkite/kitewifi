#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <algorithm>
#include <vector>
#include <map>
#include <deque>
#include <string>
#include <mutex>
#include <chrono>
#include <atomic>
#include <cstring>
#include <cstdio>
#include "app_rules.h"
#include "app_firewall.h"
#include "windivert.h"

namespace {
using namespace std;
using Clock=chrono::steady_clock;
struct Tuple {
    UINT32 local[4]{},remote[4]{};
    UINT16 port=0,peer=0,protocol=0,family=0;
    bool operator<(const Tuple& r)const{return memcmp(this,&r,sizeof r)<0;}
};
static void addr4(UINT32 *dst,DWORD ip) {dst[0]=ntohl(ip);dst[1]=0xffff;}
static void addr6(UINT32 *dst,const void *src) {
    UINT tmp[4]; memcpy(tmp,src,16);WinDivertHelperNtohIPv6Address(tmp,dst);
}
struct Packet {
    WINDIVERT_ADDRESS addr;
    vector<unsigned char> bytes;
};
struct Bucket {
    double rate=0,credit=0;
    Clock::time_point last=Clock::now();
    void reset(double mbps) {
        rate=mbps*125000.0;
        credit=0;last=Clock::now();
    }
    bool ready(size_t n,Clock::time_point now) {
        if(!rate) return true;
        credit=min(max(65535.,rate*0.05),credit+rate*chrono::duration<double>(now-last).count());
        last=now;
        return credit>=n;
    }
    void use(size_t n) {if(rate) credit-=n;}
};
struct Pipe {
    Bucket limit;
    deque<Packet> queue;
    size_t pending=0;
    double served=0;
};
struct Group {
    Pipe pipe[2];
    int weight=4;
    bool blocked=false;
    AppTraffic traffic{};
    uint64_t prev[2]{};
};
struct PathLess {
    bool operator()(const wstring& a,const wstring& b)const{return _wcsicmp(a.c_str(),b.c_str())<0;}
};
using Owners=map<Tuple,wstring>;
static Owners flows, snapshot;
static map<wstring,Group,PathLess> groups;
static mutex guard;
static Bucket total[2];
static double baseline[2];
static size_t queued=0;
static HANDLE network, wake, parent;
static atomic<bool> enabled;
static atomic<DWORD> flowError;
static AppReport report;
static AppPolicy policy,incoming;
static constexpr size_t maxBuffered=32*1024*1024;
static constexpr size_t maxPerGroup=2*1024*1024;

static DWORD WINAPI flowLoop(void*) {
    while(!enabled) Sleep(100);
    HANDLE h=WinDivertOpen("true",WINDIVERT_LAYER_FLOW,0,WINDIVERT_FLAG_SNIFF|WINDIVERT_FLAG_RECV_ONLY);
    if(h==INVALID_HANDLE_VALUE){flowError=GetLastError();return 1;}
    WINDIVERT_ADDRESS a;
    while(WinDivertRecv(h,nullptr,0,nullptr,&a)) {
        if(!enabled || a.Loopback) continue;
        const auto& f=a.Flow;
        Tuple k{};
        memcpy(k.local,f.LocalAddr,16); memcpy(k.remote,f.RemoteAddr,16);
        k.port=f.LocalPort; k.peer=f.RemotePort;k.protocol=f.Protocol;k.family=a.IPv6?6:4;
        wchar_t path[APP_PATH];
        bool found=a.Event==WINDIVERT_EVENT_FLOW_ESTABLISHED && app_path(f.ProcessId,path);
        lock_guard<mutex> lock(guard);
        if(found && flows.size()<65536) flows[k]=path;
        else {flows.erase(k);snapshot.erase(k);}
    }
    flowError=GetLastError();
    WinDivertClose(h);
    return 0;
}

// Seed established connections that predate FLOW. Never guess an owner on shared UDP ports.
template<class Table,bool tcp,bool v6>
static void readTable(Owners& out,map<DWORD,wstring>& paths) {
    DWORD n=0;
    auto read=[&](void *buf) {
        if constexpr(tcp) return GetExtendedTcpTable(buf,&n,FALSE,v6?AF_INET6:AF_INET,TCP_TABLE_OWNER_PID_ALL,0);
        else return GetExtendedUdpTable(buf,&n,FALSE,v6?AF_INET6:AF_INET,UDP_TABLE_OWNER_PID,0);
    };
    if(read(nullptr)!=ERROR_INSUFFICIENT_BUFFER || !n) return;
    vector<unsigned char> buf(n+8192);n=(DWORD)buf.size();
    if(read(buf.data())) return;
    auto t=reinterpret_cast<Table*>(buf.data());
    for(DWORD i=0;i<t->dwNumEntries;i++){
        auto& r=t->table[i];
        Tuple k{};
        k.port=ntohs((u_short)r.dwLocalPort); k.family=v6?6:4;k.protocol=tcp?6:17;
        if constexpr(v6) addr6(k.local,r.ucLocalAddr);else addr4(k.local,r.dwLocalAddr);
        if constexpr(tcp) {
            k.peer=ntohs((u_short)r.dwRemotePort);
            if(!k.peer) continue;
            if constexpr(v6) addr6(k.remote,r.ucRemoteAddr);else addr4(k.remote,r.dwRemoteAddr);
        }
        auto [it,added]=paths.try_emplace(r.dwOwningPid);
        wchar_t path[APP_PATH];
        if(added && app_path(r.dwOwningPid,path)) it->second=path;
        auto [pos,unique]=out.emplace(k,it->second);
        if(!unique && it->second!=pos->second) pos->second.clear();
    }
}
static void updateOwners() {
    Owners next;
    map<DWORD,wstring> paths;
    readTable<MIB_TCPTABLE_OWNER_PID,true,false>(next,paths);
    readTable<MIB_TCP6TABLE_OWNER_PID,true,true>(next,paths);
    readTable<MIB_UDPTABLE_OWNER_PID,false,false>(next,paths);
    readTable<MIB_UDP6TABLE_OWNER_PID,false,true>(next,paths);
    lock_guard<mutex> lock(guard);
    snapshot.swap(next);
}
static const wstring* owner(Tuple k){
    auto flow=flows.find(k);
    if(flow!=flows.end()) return &flow->second;
    if(k.protocol==17){memset(k.remote,0,16);k.peer=0;}
    auto it=snapshot.find(k);
    if(it==snapshot.end() && k.protocol==17) {
        memset(k.local,0,16);
        if(k.family==4) k.local[1]=0xffff;
        it=snapshot.find(k);
    }
    return it==snapshot.end() || it->second.empty()?nullptr:&it->second;
}
static void configure(Group& g,const wchar_t *path) {
    int i=app_find(&policy,path);
    const auto* r=i<0?nullptr:&policy.rules[i];
    g.blocked=r && r->block;
    g.weight=r?1<<(5-r->priority):4;
    g.pipe[0].limit.reset(r?r->up:0);
    g.pipe[1].limit.reset(r?r->down:0);
    wcscpy(g.traffic.path,path);
}
static void apply() {
    DWORD err=setBlocks(incoming);
    lock_guard<mutex> lock(guard);
    policy=incoming;
    enabled=policy.enabled!=0;
    report.error=err;report.revision=policy.revision;
    total[0].reset(policy.up);total[1].reset(policy.down);
    for(auto& [name,g]:groups){
        configure(g,name.c_str());
        if(!enabled || g.blocked) for(auto& p:g.pipe) {
            queued-=p.pending;p.pending=0;p.queue.clear();
        }
    }
    if(!enabled){
        groups.clear();flows.clear();snapshot.clear();
        report.unknown=report.lost=0;
    }
}
static void publish(ULONGLONG now) {
    {
        lock_guard<mutex> lock(guard);
        report.count=0;
        double dt=max(1.,double(now-report.tick));
        for(auto& [name,g]:groups) {
            for(int d=0;d<2;d++){
                g.traffic.rate[d]=(uint64_t)((g.traffic.bytes[d]-g.prev[d])*1000./dt);
                g.prev[d]=g.traffic.bytes[d];
            }
            if(report.count<APP_STATS) report.rows[report.count++]=g.traffic;
        }
        report.tick=now;
        report.pid=GetCurrentProcessId();
        if(flowError) report.error=flowError;
    }
    app_write(L"app-traffic.bin",&report,(DWORD)(offsetof(AppReport,rows)+report.count*sizeof(AppTraffic)));
}
static DWORD WINAPI control(void*) {
    ULONGLONG lastRead=0,lastSnapshot=0;
    FILETIME loaded{};
    report.tick=GetTickCount64();
    for(;;) {
        if(parent && WaitForSingleObject(parent,0)==WAIT_OBJECT_0) ExitProcess(0);
        ULONGLONG now=GetTickCount64();
        if(now-lastRead>=250) {
            WIN32_FILE_ATTRIBUTE_DATA info{};
            if(GetFileAttributesExW(L"applications.json",GetFileExInfoStandard,&info) &&
                CompareFileTime(&loaded,&info.ftLastWriteTime)!=0 && app_load(L"applications.json",&incoming)){
                loaded=info.ftLastWriteTime;
                if(incoming.revision!=policy.revision) apply();
            }
            lastRead=now;
        }
        if(enabled && now-lastSnapshot>=2000){updateOwners();lastSnapshot=now;}
        if(enabled && now-report.tick>=1000) publish(now);
        Sleep(100);
    }
}

// One scheduler for both directions. Charge virtual service by bytes / weight,
// skip rate-limited queues, and restart idle queues at the current virtual time.
static bool dispatch(int d, decltype(&WinDivertSend) sendPacket=WinDivertSend) {
    Packet packet;
    {
        lock_guard<mutex> lock(guard);
        Group *pick=nullptr;
        auto now=Clock::now();
        for(auto& [name,g]:groups) {
            auto& p=g.pipe[d];
            if(p.queue.empty() || !p.limit.ready(p.queue.front().bytes.size(),now)) continue;
            if(!pick || p.served<pick->pipe[d].served) pick=&g;
        }
        if(!pick) return false;
        auto& p=pick->pipe[d];
        size_t n=p.queue.front().bytes.size();
        if(!total[d].ready(n,now)) return false;
        packet=std::move(p.queue.front());p.queue.pop_front();
        p.pending-=n;queued-=n;
        p.limit.use(n);total[d].use(n);
        baseline[d]=max(baseline[d],p.served);
        p.served=baseline[d]+double(n)/pick->weight;
        pick->traffic.bytes[d]+=n;
    }
    if(!sendPacket(network,packet.bytes.data(),(UINT)packet.bytes.size(),nullptr,&packet.addr)) {
        lock_guard<mutex> lock(guard);report.lost++;
    }
    return true;
}
static DWORD WINAPI pump(void*) {
    for(;;){
        bool busy=dispatch(0);
        busy=dispatch(1)||busy;
        if(!busy){
            bool pending;
            {lock_guard<mutex> lock(guard);pending=queued!=0;}
            WaitForSingleObject(wake,pending?1:INFINITE);
        }
    }
}
} // namespace

extern "C" void apps_start(HANDLE handle,DWORD pid) {
    network=handle;
    if(pid) parent=OpenProcess(SYNCHRONIZE,FALSE,pid);
    if(pid && !parent) ExitProcess(5);
    wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    if(app_load(L"applications.json",&incoming)) apply();
    for(auto fn:{control,flowLoop,pump}){
        HANDLE t=CreateThread(nullptr,0,fn,nullptr,0,nullptr);
        if(!t) ExitProcess(4);
        CloseHandle(t);
    }
}
extern "C" int apps_consume(unsigned char *packet,UINT len,WINDIVERT_ADDRESS *addr) {
    if(!enabled || addr->Loopback) return 0;
    PWINDIVERT_IPHDR v4=nullptr; PWINDIVERT_IPV6HDR v6=nullptr;
    PWINDIVERT_TCPHDR tcp=nullptr; PWINDIVERT_UDPHDR udp=nullptr;
    if(!WinDivertHelperParsePacket(packet,len,&v4,&v6,nullptr,nullptr,nullptr,&tcp,&udp,
            nullptr,nullptr,nullptr,nullptr) || (!tcp && !udp) || (!v4 && !v6)) return 0;
    Tuple k{};
    int d=addr->Outbound?0:1;
    auto src=d?k.remote:k.local;auto dst=d?k.local:k.remote;
    k.family=v4?4:6;
    if(v4){addr4(src,v4->SrcAddr);addr4(dst,v4->DstAddr);}
    else {addr6(src,v6->SrcAddr);addr6(dst,v6->DstAddr);}
    k.protocol=tcp?6:17;
    k.port=ntohs(tcp?tcp->SrcPort:udp->SrcPort);
    k.peer=ntohs(tcp?tcp->DstPort:udp->DstPort);
    if(d) swap(k.port,k.peer);
    lock_guard<mutex> lock(guard);
    if(!enabled) return 0;
    const auto *path=owner(k);
    if(!path){report.unknown+=len;return 0;}
    auto it=groups.find(*path);
    if(it==groups.end()){
        if(groups.size()>=APP_STATS){report.error=ERROR_TOO_MANY_NAMES;return 0;}
        it=groups.try_emplace(*path).first;
        configure(it->second,path->c_str());
    }
    auto& g=it->second;
    if(g.blocked) return 1;
    auto& p=g.pipe[d];
    if(!total[d].rate && !p.limit.rate && p.queue.empty()){
        g.traffic.bytes[d]+=len;return 0;
    }
    size_t cap=p.limit.rate?min(maxPerGroup,(size_t)max(65535.,p.limit.rate*0.5)):maxPerGroup;
    if(queued+len>maxBuffered || p.pending+len>cap ||
       p.queue.size()>=2048) {report.lost++;return 1;}
    if(p.queue.empty()) p.served=max(p.served,baseline[d]);
    p.queue.push_back({*addr,vector<unsigned char>(packet,packet+len)});
    p.pending+=len;queued+=len;
    SetEvent(wake);
    return 1;
}
