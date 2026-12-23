// Runs in the signed-in user's tray process. Passwords never go through the HTTP API.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <wlanapi.h>
#include <winhttp.h>
#include <wincred.h>
#include <shellapi.h>
#include <algorithm>
#include <mutex>
#include <set>
#include "campus_protocol.h"

extern "C" int kwifi_campus_hotspot(void);

namespace campus {
using std::to_string;

static wstring wide(const string& s) {
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),(int)s.size(),nullptr,0);
    wstring out(n,0);
    if (n) MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),(int)s.size(),out.data(),n);
    return out;
}
static string utf8(const wstring& s) {
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),(int)s.size(),nullptr,0,nullptr,nullptr);
    string out(n,0);
    if (n) WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s.data(),(int)s.size(),out.data(),n,nullptr,nullptr);
    return out;
}
static string lower(string s) {
    for (char& c:s) if (c>='A' && c<='Z') c+='a'-'A';
    return s;
}
static bool digits(const string& s) {
    return !s.empty() && s.size()<=8 && s.find_first_not_of("0123456789")==string::npos;
}
static string param(const string& url,const string& key) {
    auto p=url.find('?');
    while (p!=string::npos) {
        ++p;
        auto end=url.find('&',p);
        if (url.compare(p,key.size()+1,key+"=")==0) {
            p+=key.size()+1;
            return url.substr(p,end-p);
        }
        p=end;
    }
    return {};
}

struct Url {
    string origin, host, path;
    INTERNET_PORT port=0;
    bool tls=false;
    explicit Url(string url) {
        if (url.empty() || url.size()>2048 || url.find_first_of("\\ \t\n\r#@")!=string::npos) return;
        if (url.find("://")==string::npos) url="http://"+url;
        auto w=wide(url);
        URL_COMPONENTS u{};
        u.dwStructSize=sizeof u;
        u.dwHostNameLength=u.dwUrlPathLength=u.dwExtraInfoLength=(DWORD)-1;
        if (!WinHttpCrackUrl(w.c_str(),0,0,&u) || !u.dwHostNameLength ||
            (u.nScheme!=INTERNET_SCHEME_HTTP && u.nScheme!=INTERNET_SCHEME_HTTPS)) return;
        host=lower(utf8(wstring(u.lpszHostName,u.dwHostNameLength)));
        if (host.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789.-")!=string::npos ||
            host=="localhost" || host.rfind("127.",0)==0 || host.rfind("169.254.",0)==0 ||
            host=="0.0.0.0" || !u.nPort) return;
        tls=u.nScheme==INTERNET_SCHEME_HTTPS;
        port=u.nPort;
        origin=(tls?"https://":"http://")+host;
        if (port!=(tls?443:80)) origin+=":"+to_string(port);
        path=u.dwUrlPathLength?utf8(wstring(u.lpszUrlPath,u.dwUrlPathLength)):"/";
        if (u.dwExtraInfoLength) path+=utf8(wstring(u.lpszExtraInfo,u.dwExtraInfoLength));
    }
};

struct Profile {
    string id,name,ssid,url,user,kind,ac,service;
    int retry=30;
    bool enabled=false,hotspot=false;
    explicit Profile(const string& json) {
        id=field(json,"id"); name=field(json,"name"); ssid=field(json,"ssid");
        url=field(json,"url"); user=field(json,"user"); kind=field(json,"kind");
        service=field(json,"service"); ac=field(json,"ac");
        enabled=j_get_int(json.c_str(),"enabled",0)==1;
        hotspot=j_get_int(json.c_str(),"hotspot",0)==1;
        retry=j_get_int(json.c_str(),"retry",30);
    }
    bool valid() const {
        return id.size()==32 && id.find_first_not_of("0123456789abcdef")==string::npos &&
            !name.empty() && name.size()<=160 && !user.empty() && user.size()<=256 &&
            ssid.size()<=32 && service.size()<=100 && (!ssid.empty() || !url.empty()) &&
            (url.empty() || !Url(url).origin.empty()) && (ac.empty() || digits(ac)) &&
            (kind=="auto" || kind=="srun" || kind=="drcom" || kind=="ruijie") &&
            retry>=10 && retry<=86400;
    }
    string json() const {
        return "{\"id\":"+quote(id)+",\"name\":"+quote(name)+",\"ssid\":"+quote(ssid)+
            ",\"url\":"+quote(url)+",\"user\":"+quote(user)+",\"kind\":"+quote(kind)+
            ",\"service\":"+quote(service)+",\"ac\":"+quote(ac)+",\"retry\":"+to_string(retry)+
            ",\"enabled\":"+to_string(enabled)+",\"hotspot\":"+to_string(hotspot)+"}";
    }
    wstring target() const { return L"kwifi/campus/"+wide(id); }
};
using Profiles=std::vector<Profile>;

static string serialize(const Profiles& list) {
    string s="[";
    for (const auto& p:list) {
        if (s.size()>1) s+=",";
        s+=p.json();
    }
    return s+"]";
}
static bool readProfiles(const wstring& path,Profiles& list) {
    HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    if (file==INVALID_HANDLE_VALUE) return GetLastError()==ERROR_FILE_NOT_FOUND;
    DWORD size=GetFileSize(file,nullptr), got=0;
    string data(size<=1024*1024?size:0,0);
    bool ok=!data.empty() && ReadFile(file,data.data(),size,&got,nullptr) && got==size;
    CloseHandle(file);
    if (!ok || data.front()!='[') return false;
    const char* at=j_skip_ws(data.c_str()+1);
    Profiles loaded;
    while (*at=='{') {
        auto end=j_skip_value(at);
        Profile p(string(at,end));
        if (!p.valid() || loaded.size()>=64) return false;
        loaded.push_back(p);
        at=j_skip_ws(end);
        if (*at!=',') break;
        at=j_skip_ws(at+1);
    }
    if (*at!=']' || *j_skip_ws(at+1)) return false;
    list.swap(loaded);
    return true;
}
static bool saveProfiles(const wstring& path,const Profiles& list) {
    auto tmp=path+L".tmp";
    string data=serialize(list);
    HANDLE f=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (f==INVALID_HANDLE_VALUE) return false;
    DWORD n=0;
    bool ok=WriteFile(f,data.data(),(DWORD)data.size(),&n,nullptr) && n==data.size() && FlushFileBuffers(f);
    CloseHandle(f);
    if (ok && MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) return true;
    DeleteFileW(tmp.c_str());
    return false;
}
static bool storePass(const Profile& p,string& pass) {
    auto target=p.target();
    CREDENTIALW c{};
    c.Type=CRED_TYPE_GENERIC;
    c.Persist=CRED_PERSIST_LOCAL_MACHINE;
    c.TargetName=target.data();
    c.CredentialBlob=(LPBYTE)pass.data();
    c.CredentialBlobSize=(DWORD)pass.size();
    return CredWriteW(&c,0)!=FALSE;
}
struct Network {
    string ssid,ip,key;
    bool wifi=false;
};
struct Response {
    DWORD status=0;
    string body,location;
};
static Response request(const Url&,const string&,const string& post={});

#ifdef KWIFI_CAMPUS_TEST
static Network network();
static string password(const Profile&);
#else
static string password(const Profile& p) {
    PCREDENTIALW cred=nullptr;
    if (!CredReadW(p.target().c_str(),CRED_TYPE_GENERIC,0,&cred)) return {};
    string pass((char*)cred->CredentialBlob,cred->CredentialBlobSize);
    SecureZeroMemory(cred->CredentialBlob,cred->CredentialBlobSize);
    CredFree(cred);
    return pass;
}

static Network network() {
    Network net;
    MIB_IPFORWARDROW route{};
    if (GetBestRoute(inet_addr("1.1.1.1"),0,&route)!=NO_ERROR) return net;
    ULONG len=16384;
    std::vector<BYTE> mem(len);
    auto adapters=(IP_ADAPTER_ADDRESSES*)mem.data();
    DWORD rc=GetAdaptersAddresses(AF_INET,0,nullptr,adapters,&len);
    if (rc==ERROR_BUFFER_OVERFLOW) {
        mem.resize(len); adapters=(IP_ADAPTER_ADDRESSES*)mem.data();
        rc=GetAdaptersAddresses(AF_INET,0,nullptr,adapters,&len);
    }
    if (rc!=NO_ERROR) return net;
    for (auto a=adapters; a; a=a->Next) {
        if (a->IfIndex!=route.dwForwardIfIndex || a->OperStatus!=IfOperStatusUp) continue;
        for (auto u=a->FirstUnicastAddress; u; u=u->Next) {
            if (u->Address.lpSockaddr->sa_family!=AF_INET) continue;
            char ip[16]={};
            InetNtopA(AF_INET,&((sockaddr_in*)u->Address.lpSockaddr)->sin_addr,ip,sizeof ip);
            net.ip=ip;
            break;
        }
        net.wifi=a->IfType==IF_TYPE_IEEE80211;
        if (net.wifi) {
            HANDLE wlan=nullptr;
            DWORD v=0,size=0;
            GUID guid{};
            if (CLSIDFromString(wide(a->AdapterName).c_str(),&guid)==S_OK &&
                WlanOpenHandle(2,nullptr,&v,&wlan)==ERROR_SUCCESS) {
                WLAN_CONNECTION_ATTRIBUTES* attr=nullptr;
                if (WlanQueryInterface(wlan,&guid,wlan_intf_opcode_current_connection,nullptr,
                    &size,(void**)&attr,nullptr)==ERROR_SUCCESS) {
                    auto& ssid=attr->wlanAssociationAttributes.dot11Ssid;
                    net.ssid.assign((char*)ssid.ucSSID,ssid.uSSIDLength);
                    if (wide(net.ssid).empty()) net.ssid.clear();
                    WlanFreeMemory(attr);
                }
                WlanCloseHandle(wlan,nullptr);
            }
        }
        if (!net.ip.empty()) net.key=string(a->AdapterName)+"|"+net.ip+"|"+
            to_string(route.dwForwardNextHop)+"|"+net.ssid;
        break;
    }
    return net;
}

struct HttpHandle {
    HINTERNET h;
    ~HttpHandle(){ if (h) WinHttpCloseHandle(h); }
};
static Response request(const Url& url,const string& path,const string& post) {
    if (url.origin.empty()) return {};
    HttpHandle session{WinHttpOpen(L"kitewifi",WINHTTP_ACCESS_TYPE_NO_PROXY,nullptr,nullptr,0)};
    if (!session.h) return {};
    WinHttpSetTimeouts(session.h,3000,3500,3500,4000);
    HttpHandle conn{WinHttpConnect(session.h,wide(url.host).c_str(),url.port,0)};
    if (!conn.h) return {};
    HttpHandle req{WinHttpOpenRequest(conn.h,post.empty()?L"GET":L"POST",wide(path).c_str(),
        nullptr,nullptr,nullptr,WINHTTP_FLAG_REFRESH|(url.tls?WINHTTP_FLAG_SECURE:0))};
    if (!req.h) return {};
    DWORD disable=WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_COOKIES;
    if (!WinHttpSetOption(req.h,WINHTTP_OPTION_DISABLE_FEATURE,&disable,sizeof disable)) return {};
    auto headers=post.empty()?L"Cache-Control: no-cache\r\n":
        L"Content-Type: application/x-www-form-urlencoded; charset=UTF-8\r\n";
    if (!WinHttpSendRequest(req.h,headers,-1,post.empty()?nullptr:(void*)post.data(),
        (DWORD)post.size(),(DWORD)post.size(),0) || !WinHttpReceiveResponse(req.h,nullptr)) return {};
    Response r;
    DWORD len=sizeof r.status;
    WinHttpQueryHeaders(req.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&r.status,&len,nullptr);
    if (r.status>=300 && r.status<400) {
        wchar_t dest[2049]{};
        len=sizeof dest;
        if (WinHttpQueryHeaders(req.h,WINHTTP_QUERY_LOCATION,nullptr,dest,&len,nullptr)) r.location=utf8(dest);
        return r;
    }
    char buf[4096];
    DWORD n=0;
    auto deadline=GetTickCount64()+5500;
    while (r.body.size()<256*1024 && GetTickCount64()<deadline) {
        if (!WinHttpReadData(req.h,buf,sizeof buf,&n)) return {};
        if (!n) break;
        r.body.append(buf,n);
    }
    return r;
}

#endif

static bool online() {
    auto r=request(Url("https://connectivitycheck.platform.hicloud.com"),"/generate_204");
    if (r.status==204 && r.body.empty()) return true;
    r=request(Url("https://www.apple.com"),"/library/test/success.html");
    return r.status==200 && r.body.size()<1024 && lower(r.body).find("<body>success</body>")!=string::npos;
}
static string detectPortal() {
    auto r=request(Url("http://www.msftconnecttest.com"),"/connecttest.txt");
    if (!r.location.empty()) return r.location;
    auto pos=r.body.find("http");
    if (pos==string::npos) return {};
    return r.body.substr(pos,r.body.find_first_of("'\" \r\n<>",pos)-pos);
}
static string identify(const string& data) {
    auto s=lower(data);
    if (s.find("srun")!=string::npos || s.find("深澜")!=string::npos) return "srun";
    if (s.find("drcom")!=string::npos || s.find("dr.com")!=string::npos ||
        s.find("/eportal/portal/login")!=string::npos) return "drcom";
    if (s.find("ruijie")!=string::npos || s.find("/eportal/index.jsp")!=string::npos ||
        s.find("/eportal/interface.do")!=string::npos) return "ruijie";
    return {};
}


struct Match {
    string kind,ac,query;
};
static Match match(const Profile& p,const string& redirect) {
    Url portal(p.url), dest(redirect);
    Match m;
    if (portal.origin.empty()) return m;
    bool same=dest.origin==portal.origin;
    if (!redirect.empty() && !same && !dest.origin.empty() && !identify(redirect).empty()) return m;
    // Only a live portal or its matching redirect can select a URL-only profile.
    auto page=request(portal,portal.path);
    string evidence=page.body;
    if (!page.location.empty() && (page.location[0]=='/' || Url(page.location).origin==portal.origin))
        evidence+=" "+page.location;
    if (same) evidence+=" "+redirect;
    string kind=identify(evidence);
    if (kind.empty() && p.kind=="srun" && page.status) {
        // Some landing pages only contain a script redirect. The SRUN status
        // endpoint identifies the portal without submitting a username or password.
        auto status=request(portal,"/cgi-bin/rad_user_info?callback=kwifi");
        if (status.status==200 && (identify(status.body)=="srun" ||
            status.body.find("not_online_error")!=string::npos)) kind="srun";
    }
    if (kind.empty() && (same || !p.ssid.empty()) && page.status==200)
        kind=p.kind=="auto"?identify(p.url):p.kind;
    if (kind.empty() || (p.kind!="auto" && p.kind!=kind)) return {};
    m.kind=kind;
    m.ac=p.ac;
    if (m.ac.empty()) m.ac=param(p.url,"ac_id");
    if (m.ac.empty() && same) m.ac=param(redirect,"ac_id");
    if (m.ac.empty()) m.ac=param(page.location,"ac_id");
    if (!digits(m.ac)) m.ac="1";
    string q=same?redirect:p.url;
    if (q.find('?')!=string::npos) m.query=q.substr(q.find('?')+1);
    return m;
}

static bool rejected(const string& response) {
    auto s=lower(response);
    for (auto err:{"e2531","e2553","e2901","e2902","e2903","e2904","e2905","e2906",
                   "password error","invalid password","password is incorrect","invalid user",
                   "user not found","密码错误","密码不正确","账号错误","用户不存在","密码有误",
                   "账户已锁","账号已锁","账号或密码","用户名或密码","认证失败"})
        if (s.find(err)!=string::npos) return true;
    return false;
}

struct State {
    std::mutex mutex;
    HANDLE wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    wstring path;
    Profiles profiles;
    Network net;
    std::set<string> paused;
    string current,status="等待网络",discovered,test;
    std::vector<string> logs;
    bool broken=false, boot=false;
    unsigned revision=0;
    ULONGLONG due=0;
};
// The worker lives until process exit and never touches the WebView directly.
static State& state() { static auto* instance=new State; return *instance; }
using Lock=std::lock_guard<std::mutex>;

static void reportLocked(State& s,string id,string status,int seconds=0) {
    if (id!=s.current || status!=s.status) {
        SYSTEMTIME t; GetLocalTime(&t);
        char time[16]; snprintf(time,sizeof time,"%02d:%02d:%02d  ",t.wHour,t.wMinute,t.wSecond);
        string prefix;
        for (auto& p:s.profiles) if (p.id==id) prefix=p.name+" · ";
        s.logs.insert(s.logs.begin(),time+prefix+status);
        if (s.logs.size()>20) s.logs.pop_back();
    }
    s.status=status;
    s.current=id;
    s.due=seconds?GetTickCount64()+seconds*1000ULL:0;
}

struct Cycle {
    State& s;
    Network net;
    unsigned rev;
    bool valid() const {
        if (network().key!=net.key) return false;
        Lock lock(s.mutex);
        return rev==s.revision;
    }
    void report(const string& id,string msg,int seconds=0) {
        Lock lock(s.mutex);
        if (rev==s.revision) reportLocked(s,id,msg,seconds);
    }
    bool wait(int ms) {
        return WaitForSingleObject(s.wake,ms)==WAIT_TIMEOUT && valid();
    }
    string authenticate(const Profile& p,const Match& m,string& pass) {
        Url portal(p.url);
        string user=escape(p.user);
        if (m.kind=="srun") {
            auto r=request(portal,"/cgi-bin/get_challenge?callback=kwifi&username="+user+
                "&ip="+net.ip+"&_="+to_string(GetTickCount64()));
            auto pos=r.body.find('{');
            if (pos==string::npos || r.status!=200) return "无法获取深澜认证参数";
            string json=r.body.substr(pos);
            auto token=field(json,"challenge"), ip=field(json,"client_ip");
            if (token.size()<16 || token.size()>256) return "深澜认证参数无效";
            IN_ADDR addr;
            if (InetPtonA(AF_INET,ip.c_str(),&addr)!=1) ip=net.ip;
            auto query=srunQuery(p.user,pass,ip,m.ac,token);
            if (query.empty()) return "深澜请求生成失败";
            if (!valid()) return "网络已切换";
            return request(portal,query).body;
        }
        if (!valid()) return "网络已切换";
        if (m.kind=="drcom") {
            return request(portal,"/eportal/portal/login?callback=dr1003&login_method=1&user_account="+
                user+"&user_password="+escape(pass)+"&wlan_user_ip="+net.ip+
                "&wlan_user_ipv6=&wlan_user_mac=000000000000&wlan_ac_ip="+
                escape(param("?"+m.query,"wlanacip"))+"&jsVersion=4.1.3&terminal_type=1&lang=zh-cn").body;
        }
        if (m.query.empty()) return "锐捷缺少当前网络的认证参数";
        return request(portal,"/eportal/InterFace.do?method=login","userId="+user+
            "&password="+escape(pass)+"&service="+escape(p.service)+"&queryString="+escape(m.query)+
            "&operatorPwd=&operatorUserId=&validcode=&passwordEncrypt=false").body;
    }
};

static DWORD WINAPI monitor(void*) {
    State& s=state();
    string previous,handled,active;
    unsigned lastRev=0;
    ULONGLONG next=0;
    bool wasOnline=false;
    for (;;) {
        // No WLAN polling or external probes until the user enables a profile.
        bool idle;
        {
            Lock lock(s.mutex);
            idle=s.test.empty() && !s.boot && std::none_of(s.profiles.begin(),s.profiles.end(),
                [](const Profile& p){return p.enabled;});
            if (idle && s.current.empty()) reportLocked(s,{},"暂无启用的配置");
        }
        if (idle) {
            WaitForSingleObject(s.wake,INFINITE);
            continue;
        }
        auto net=network();
        auto now=GetTickCount64();
        bool changed=net.key!=previous;
        if (changed) {
            previous=net.key;
            handled.clear(); active.clear(); wasOnline=false;
        }
        Profiles list;
        unsigned rev;
        string test;
        bool boot;
        {
            Lock lock(s.mutex);
            s.net=net;
            rev=s.revision;
            if (changed) s.discovered.clear();
            if (lastRev!=rev) wasOnline=false;
            if (changed || lastRev!=rev) next=0;
            lastRev=rev;
            if (now>=next) {
                ResetEvent(s.wake);
                list=s.profiles; test.swap(s.test);
            }
            boot=s.boot;
        }
        if (now<next) {
            WaitForSingleObject(s.wake,(DWORD)std::min<ULONGLONG>(next-now,2500));
            if (GetTickCount64()-now>12000) next=0; // woke from sleep
            continue;
        }
        Cycle c{s,net,rev};
        next=now+30000;
        if (net.key.empty()) {
            c.report({},"等待网络连接"); continue;
        }
        bool enabled=false,matched=false;
        string redirect;
        bool detected=false,probed=false,ok=false;
        for (auto& p:list) {
            if (!test.empty() && p.id!=test) continue;
            if (!p.enabled && test.empty()) continue;
            enabled=true;
            if (!p.ssid.empty() && p.ssid!=net.ssid) continue;
            if (!probed) {
                if (!wasOnline) c.report(p.id,"正在检测公网连接");
                ok=online();
                if (!ok && wasOnline) {
                    c.report(active,"正在复查公网连接");
                    if (!c.wait(2500)) break;
                    ok=online();
                }
                probed=true;
            }
            if (!c.valid()) break;
            if (!ok && !detected) {
                redirect=detectPortal();
                detected=true;
            }
            if (!c.valid()) break;
            if (p.url.empty() && !ok) {
                matched=true;
                Url candidate(redirect);
                Lock lock(s.mutex);
                if (rev==s.revision) {
                    s.discovered=candidate.origin;
                    string ac=param(redirect,"ac_id");
                    if (!candidate.origin.empty() && digits(ac)) s.discovered+="/?ac_id="+ac;
                    reportLocked(s,p.id,candidate.origin.empty()?"请编辑配置，填写认证网址":"已发现门户，请编辑配置并确认网址",p.retry);
                    next=s.due;
                }
                break;
            }
            Match m;
            // While online the saved SSID or a previously verified URL on the
            // same network is enough. Every login requires fresh portal evidence.
            bool cached=ok && (!p.ssid.empty() || (wasOnline && active==p.id));
            if (!cached && !p.url.empty()) {
                m=match(p,redirect);
                if (m.kind.empty()) {
                    if (p.ssid.empty() && test.empty()) {
                        next=std::min<ULONGLONG>(next,GetTickCount64()+p.retry*1000ULL);
                        continue;
                    }
                    matched=true;
                    c.report(p.id,"未识别认证门户，请检查网址和协议",p.retry);
                    next=GetTickCount64()+p.retry*1000ULL;
                    break;
                }
            }
            matched=true;
            active=p.id;
            if (!c.valid()) break;
            if (!test.empty()) {
                c.report(p.id,ok?"测试通过 · 公网可用":"门户可达 · 公网不可用，测试未提交账号");
                next=GetTickCount64()+5000;
                break;
            }
            wasOnline=ok;
            if (!ok) {
                if (m.kind.empty()) {
                    c.report(p.id,"公网不可用，等待认证门户",p.retry);
                    next=GetTickCount64()+p.retry*1000ULL; break;
                }
                {
                    Lock lock(s.mutex);
                    if (s.paused.count(p.id)) {
                        reportLocked(s,p.id,"账号或密码有误，已暂停重试"); break;
                    }
                }
                if (!c.valid()) break;
                auto pass=password(p);
                if (pass.empty()) { c.report(p.id,"请重新保存密码"); break; }
                c.report(p.id,"正在登录校园网");
                auto response=c.authenticate(p,m,pass);
                SecureZeroMemory(pass.data(),pass.size());
                if (!c.valid()) break;
                if (rejected(response)) {
                    Lock lock(s.mutex);
                    if (rev==s.revision) {
                        s.paused.insert(p.id);
                        reportLocked(s,p.id,"认证被拒绝，已暂停重试，请检查账号密码");
                    }
                    break;
                }
                c.report(p.id,"正在验证公网连接");
                if (!c.wait(2000)) break;
                ok=online();
                if (!ok && c.wait(2500)) ok=online();
                if (!ok) {
                    string reason="登录后公网仍不可用";
                    if (response.empty()) reason="认证请求无响应";
                    else if (response=="无法获取深澜认证参数" || response=="深澜认证参数无效" ||
                             response=="深澜请求生成失败" || response=="锐捷缺少当前网络的认证参数")
                        reason=response;
                    c.report(p.id,reason,p.retry); next=GetTickCount64()+p.retry*1000ULL;
                    break;
                }
                handled.clear();
            }
            if (!c.valid()) break;
            wasOnline=true;
            string status="已联网";
            if (p.hotspot && handled!=p.id) {
                c.report(p.id,"已联网 · 正在开启热点");
                int result=kwifi_campus_hotspot();
                if (result>0) handled=p.id;
                else status+=result<0?" · 开启热点需要管理员权限":" · 热点启动失败";
            }
            c.report(p.id,status);
            next=GetTickCount64()+30000;
            break;
        }
        if (!c.valid()) { next=0; continue; }
        if (!matched) {
            active.clear(); wasOnline=false;
            c.report(test,!enabled?"暂无启用的配置":
                net.wifi && net.ssid.empty()?"无法读取 Wi-Fi 名称，请检查系统位置权限":"当前网络未匹配");
        }
        if (boot && test.empty()) {
            { Lock lock(s.mutex); s.boot=false; }
            if (!matched && (probed ? ok : online()) && c.valid()) kwifi_campus_hotspot();
        }
        if (next<=GetTickCount64()) next=GetTickCount64()+30000;
    }
}


static string edit(State& s,const string& cmd,const string& json) {
    if (s.broken) return "校园网配置无法读取，已停止写入，请检查 campus.json";
    string id=field(json,"id");
    Profiles list=s.profiles;
    auto it=std::find_if(list.begin(),list.end(),[&](const Profile& p){return p.id==id;});
    if (it==list.end() && cmd!="save") return "配置不存在";
    s.test.clear();
    if (cmd=="test") {
        s.test=id;
        reportLocked(s,id,"正在检测当前网络");
        return {};
    }
    string oldPass,pass;
    bool remove=false;
    Profile p(json);
    if (cmd=="delete") {
        list.erase(it); remove=true;
    } else if (cmd=="toggle") {
        it->enabled=!it->enabled;
    } else if (cmd=="up") {
        if (it!=list.begin()) std::iter_swap(it,it-1);
    } else if (cmd=="save") {
        if (!p.valid()) return "请检查名称、Wi-Fi、网址、账号和重连间隔";
        pass=field(json,"password");
        if (pass.size()>CRED_MAX_CREDENTIAL_BLOB_SIZE) return "密码过长";
        if (it==list.end()) {
            if (list.size()>=64) return "最多保存 64 条配置";
            if (pass.empty()) return "请输入密码";
            list.push_back(p);
        } else {
            oldPass=password(*it);
            if (pass.empty() && oldPass.empty()) return "请重新输入密码";
            if (pass.empty() && (Url(it->url).origin!=Url(p.url).origin || it->user!=p.user ||
                it->kind!=p.kind)) return "更换认证地址、协议或账号时请重新输入密码";
            *it=p;
        }
        if (!pass.empty() && !storePass(p,pass)) return "无法写入 Windows 凭据管理器";
    } else return "未知操作";
    if (!saveProfiles(s.path,list)) {
        if (!pass.empty()) {
            if (!oldPass.empty()) storePass(p,oldPass);
            else CredDeleteW(p.target().c_str(),CRED_TYPE_GENERIC,0);
        }
        return "无法保存校园网配置";
    }
    s.profiles.swap(list);
    reportLocked(s,{},"正在匹配网络");

    if (remove || cmd=="save") s.paused.erase(id);
    if (remove && !CredDeleteW(p.target().c_str(),CRED_TYPE_GENERIC,0) && GetLastError()!=ERROR_NOT_FOUND)
        return "已移除配置，凭据清理失败，请检查 Windows 凭据管理器";
    return {};
}

static wstring message(const wstring& input) {
    auto& s=state();
    Lock lock(s.mutex);
    string json=utf8(input);
    string cmd=field(json,"cmd"), error;
    if (cmd=="login" && !s.broken) {
        const auto id=field(json,"id");
        auto it=std::find_if(s.profiles.begin(),s.profiles.end(),[&](const Profile& p){return p.id==id;});
        if(it==s.profiles.end()) error="配置不存在";
        else {
            Url portal(it->url);
            if(portal.origin.empty() || portal.path.find('"')!=string::npos) error="请先确认校园网认证网址";
            else if((INT_PTR)ShellExecuteW(nullptr,L"open",wide(portal.origin+portal.path).c_str(),
                                         nullptr,nullptr,SW_SHOWNORMAL)<=32)
                error="无法打开认证页，请检查系统默认浏览器设置";
        }
    } else if (cmd=="refresh") {
        s.net=network();
    } else if (cmd!="state") {
        error=edit(s,cmd,json);
        if (error.empty() || cmd=="delete") {
            ++s.revision;
            SetEvent(s.wake);
        }
    }
    if (s.broken) error="校园网配置或监控启动失败，请检查 campus.json";
    auto now=GetTickCount64();
    string result="{\"campus\":true,\"cmd\":"+quote(cmd)+",\"error\":"+quote(error)+
        ",\"profiles\":"+serialize(s.profiles)+",\"ssid\":"+quote(s.net.ssid)+
        ",\"current\":"+quote(s.current)+",\"status\":"+quote(s.status)+
        ",\"seconds\":"+to_string(s.due>now?(s.due-now+999)/1000:0)+
        ",\"discovered\":"+quote(s.discovered)+",\"logs\":[";
    for (size_t i=0;i<s.logs.size();++i) {
        if (i) result+=",";
        result+=quote(s.logs[i]);
    }
    return wide(result+"]}");
}
} // namespace campus

std::wstring campus_message(const std::wstring& input) { return campus::message(input); }

extern "C" int campus_init(const wchar_t* dir) {
    auto& s=campus::state();
    s.path=std::wstring(dir)+L"\\campus.json";
    s.broken=!s.wake || !campus::readProfiles(s.path,s.profiles);
    bool enabled=std::any_of(s.profiles.begin(),s.profiles.end(),[](const auto& p){return p.enabled;});

    return enabled;
}

extern "C" void campus_start(int boot) {
    auto& s=campus::state();
    s.boot=boot;
    if (s.broken) return;
    HANDLE thread=CreateThread(nullptr,0,campus::monitor,nullptr,0,nullptr);
    if (thread) CloseHandle(thread);
    else s.broken=true;
}
