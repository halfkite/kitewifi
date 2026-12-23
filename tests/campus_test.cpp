// Offline integration test. No real network, user credentials or hotspot changes.
// zig c++ -std=c++17 tests/campus_test.cpp -o builds/campus-test.exe -lwinhttp -lws2_32 -lole32 -ladvapi32 -lbcrypt
#define KWIFI_CAMPUS_TEST
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <string>
static std::wstring browserUrl;
static HINSTANCE fakeBrowser(HWND,LPCWSTR,LPCWSTR url,LPCWSTR,LPCWSTR,int) {
    browserUrl=url;
    return (HINSTANCE)33;
}
#define ShellExecuteW fakeBrowser
#include "../native/campus.cpp"
#undef ShellExecuteW
#include <atomic>
#include <cassert>

static std::atomic<int> starts{0}, attempts{0};
static std::atomic<bool> connected{false}, rejectLogin{false}, changed{false};
extern "C" int kwifi_campus_hotspot(void) {
    assert(connected && !changed);
    ++starts;
    return 1;
}
namespace campus {
static Network network() {
    return changed ? Network{"Guest","192.0.2.9","b",true} : Network{"Campus","192.0.2.8","a",true};
}
static string password(const Profile&) { return "fake-test-only"; }
static Response request(const Url& dest,const string& path,const string&) {
    assert(!dest.origin.empty());
    if (dest.host=="connectivitycheck.platform.hicloud.com")
        return connected ? Response{204} : Response{302,"","http://school.test/srun_portal"};
    if (dest.host=="www.apple.com") return {200,"<html>login</html>"};
    if (dest.host=="www.msftconnecttest.com") return {302,"","http://school.test/srun_portal?ac_id=2"};
    assert(dest.origin=="http://school.test");
    if (path.find("/cgi-bin/get_challenge?")==0)
        return {200,R"(kwifi({"challenge":"0123456789abcdef0123456789abcdef","client_ip":"192.0.2.8"}))"};
    if (path.find("/cgi-bin/srun_portal?")==0) {
        assert(path.find("ac_id=2&ip=192.0.2.8")!=string::npos);
        assert(path.find("fake-test-only")==string::npos && path.find("%7BSRBX1%7D")!=string::npos);
        ++attempts;
        if (rejectLogin) return {200,"E2901"};
        if (attempts>=2) connected=true;
        return {200,R"({"error":"ok"})"};
    }
    return {200,"srun_portal"};
}
static void until(const char* expected, int seconds=10) {
    auto deadline=GetTickCount64()+seconds*1000;
    for (;;) {
        {
            auto& s=state();
            Lock lock(s.mutex);
            if (s.status.find(expected)!=string::npos) return;
            if (GetTickCount64()>deadline) {
                fprintf(stderr,"timeout waiting for %s, status %s\n",expected,s.status.c_str());
                abort();
            }
        }
        Sleep(50);
    }
}
}
int main() {
    using namespace campus;
    WSADATA w;
    assert(WSAStartup(MAKEWORD(2,2),&w)==0);
    assert(Url("http://127.0.0.1/").origin.empty());
    assert(Url("http://school.test:801/index?a=b").path=="/index?a=b");
    assert(Url("https://example.test/").origin=="https://example.test");
    assert(escape("a+b @")=="a%2Bb%20%40");
    assert(digest(BCRYPT_MD5_ALGORITHM,"The quick brown fox jumps over the lazy dog","key")==
           "80070713463e7749b90c2dc24911e275");
    assert(!online());
    assert(identify("DRCOM")=="drcom" && identify("/eportal/index.jsp")=="ruijie");
    Profile p(R"({"id":"0123456789abcdef0123456789abcdef","name":"学校","url":"http://school.test/","kind":"srun","user":"demo","enabled":1,"hotspot":1,"retry":10})");
    assert(p.valid());
    assert(match(p,"http://other.test/srun_portal").kind.empty());
    Profile disabled(p.json()); disabled.enabled=false; disabled.id[0]='a';
    auto& s=state();
    s.profiles={disabled,p};
    assert(serialize(s.profiles).find("fake-test-only")==string::npos);
    assert(Profile(p.json()).name=="学校");
    auto path=L"builds\\campus-test-"+std::to_wstring(GetCurrentProcessId())+L".json";
    assert(saveProfiles(path,s.profiles));
    Profiles loaded;
    assert(readProfiles(path,loaded) && serialize(loaded)==serialize(s.profiles));
    assert(DeleteFileW(path.c_str()));
    campus_start(0);
    until("公网仍不可用");
    assert(attempts==1 && starts==0);
    Sleep(800);
    assert(attempts==1);
    until("已联网",18);
    until("已联网");
    Sleep(100);
    assert(attempts==2 && starts==1);
    auto command=[&](const string& cmd) {
        auto reply=message(wide("{\"cmd\":"+quote(cmd)+",\"id\":"+quote(p.id)+"}"));
        assert(field(utf8(reply),"error").empty());
    };
    command("login");
    assert(browserUrl==L"http://school.test/");
    Sleep(300);
    assert(attempts==2 && starts==1);
    connected=false; rejectLogin=true;
    { Lock lock(s.mutex); ++s.revision; SetEvent(s.wake); }
    until("已暂停重试");
    assert(attempts==3 && starts==1);
    command("test");
    until("测试未提交账号");
    assert(attempts==3);
    changed=true;
    { Lock lock(s.mutex); s.profiles[1].ssid="Campus"; ++s.revision; SetEvent(s.wake); }
    until("未匹配");
    assert(attempts==3 && starts==1);
    puts("PASS offline portal, profile persistence, retry interval, hotspot gate, duplicate suppression, password pause, test and SSID switch");
}
