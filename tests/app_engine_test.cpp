// Offline test: no driver handle, firewall changes or external network access.
#include "../native/app_engine.cpp"
#include <cassert>

static int sent;
static BOOL fakeSend(HANDLE,const void*,UINT,UINT*,const WINDIVERT_ADDRESS*) {sent++;return TRUE;}

int main() {
    const char raw[]=R"({"revision":1,"enabled":1,"up":0,"down":0,"rules":[{"path":"C:\\游戏\\browser.exe","up":1.25,"down":2,"priority":1,"block":0}]})";
    assert(app_write(L"apps-test.json",raw,sizeof(raw)-1));
    assert(app_load(L"apps-test.json",&incoming));
    assert(incoming.count==1 && incoming.rules[0].up==1.25);
    assert(app_find(&incoming,L"c:\\游戏\\BROWSER.EXE")==0);
    assert(app_find(&incoming,L"D:\\游戏\\browser.exe")==-1);
    assert(!app_allowed(L"C:\\Windows\\System32\\svchost.exe"));
    assert(app_number("{\"up\":-1}","up")==-1);
    assert(app_number("{\"up\":1e555}","up")==-1);
    assert(app_number("{\"up\":0.0001}","up")==-1);
    assert(app_number("{\"up\":0}","up")==0);
    policy=incoming;
    enabled=true;
    wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    Tuple key{};
    key.port=12345;key.peer=443;key.family=4;key.protocol=17;
    key.local[0]=0x0a000001;key.remote[0]=0xc0000201;
    key.local[1]=key.remote[1]=0xffff;
    auto path=incoming.rules[0].path;
    flows[key]=path;
    unsigned char packet[]={0x45,0,0,28,0,0,0,0,64,17,0,0,10,0,0,1,192,0,2,1,0x30,0x39,1,0xbb,0,8,0,0};
    WINDIVERT_ADDRESS wd{};wd.Outbound=1;
    assert(apps_consume(packet,sizeof packet,&wd));
    auto& g=groups.at(path);
    assert(g.pipe[0].pending==28 && g.pipe[1].pending==0 && g.weight==16);
    g.pipe[0].limit.last=Clock::now()-chrono::seconds(1);
    assert(dispatch(0,fakeSend) && sent==1);
    wd.Outbound=0;
    for(int i=0;i<4;i++) std::swap(packet[12+i],packet[16+i]);
    for(int i=0;i<2;i++) std::swap(packet[20+i],packet[22+i]);
    assert(apps_consume(packet,sizeof packet,&wd) && g.pipe[1].pending==28);
    g.pipe[1].limit.last=Clock::now()-chrono::seconds(1);
    assert(dispatch(1,fakeSend) && sent==2);
    g.blocked=true;
    assert(apps_consume(packet,sizeof packet,&wd) && !dispatch(1,fakeSend));
    flows.clear();
    assert(!apps_consume(packet,sizeof packet,&wd));
    assert(report.unknown==28);
    unsigned char v6[48]={0x60,0,0,0,0,8,17,64};
    v6[8]=0x20;v6[9]=1;v6[23]=1;
    v6[24]=0x20;v6[25]=1;v6[39]=2;
    v6[40]=0x30;v6[41]=0x39;v6[42]=1;v6[43]=0xbb;v6[45]=8;
    Tuple k6{};k6.port=12345;k6.peer=443;k6.family=6;k6.protocol=17;
    k6.local[3]=k6.remote[3]=0x20010000;k6.local[0]=1;k6.remote[0]=2;
    flows[k6]=path;
    wd.Outbound=1;wd.IPv6=1;
    assert(apps_consume(v6,sizeof v6,&wd) && !dispatch(0,fakeSend));
    g.blocked=false;
    assert(apps_consume(v6,sizeof v6,&wd) && g.pipe[0].pending==48);
    g.pipe[0].limit.last=Clock::now()-chrono::seconds(1);
    assert(dispatch(0,fakeSend) && sent==3);
    flows.clear();
    Tuple wildcard{};wildcard.family=6;wildcard.port=k6.port;wildcard.protocol=17;
    snapshot[wildcard]=path;
    assert(owner(k6) && *owner(k6)==path);
    snapshot[wildcard].clear();
    assert(!owner(k6));
    Bucket b;b.reset(.008);
    auto now=b.last;
    assert(!b.ready(1000,now+chrono::milliseconds(999)) && b.ready(1000,now+chrono::seconds(1)));
    b.use(1000);
    assert(!b.ready(1,now+chrono::seconds(1)));
    groups.clear();
    for(int weight:{1,16}){
        auto& group=groups[std::to_wstring(weight)];
        group.weight=weight;
        for(int i=0;i<200;i++){
            group.pipe[0].queue.push_back({wd,vector<unsigned char>(1000)});
            group.pipe[0].pending+=1000;queued+=1000;
        }
    }
    for(int i=0;i<170;i++) assert(dispatch(0,fakeSend));
    assert(groups.at(L"16").traffic.bytes[0]==160000);
    assert(groups.at(L"1").traffic.bytes[0]==10000);
    CloseHandle(wake);
    puts("PASS: app policy, protected paths, flow attribution, bidirectional pacing, block, weighted scheduling");
}
