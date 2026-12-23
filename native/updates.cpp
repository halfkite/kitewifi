// Trusted release metadata comes only from GitHub. Mirrors provide bytes only.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <dpapi.h>
#include <array>
#include <atomic>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "json_scan.h"
#include "version.h"

namespace updates {
using namespace std;
constexpr size_t maxManifest=1024*1024, maxPackage=256*1024*1024;
const string api="https://api.github.com/repos/halfkite/kitewifi/releases/latest";
const string base="https://github.com/halfkite/kitewifi/releases/download/";
const string mirrors[]={"","https://gh-proxy.com/","https://gh-proxy.org/"};
struct Asset { string name,sha; size_t size=0; };
struct Release {string version,notes; Asset files[2];};
static string field(const char* json,const char* key){
    const char *end=nullptr,*v=j_find(json,key,&end);
    if(!v || *v!='"') return {};
    vector<char> buf(end-v+1);
    j_get_str(json,key,buf.data(),buf.size());
    return buf.data();
}
static string quote(const string& s) {
    string out="\"";
    for(unsigned char c:s) {
        if(c=='"'||c=='\\') out+='\\';
        if(c=='\n') out+="\\n";
        else if(c=='\t') out+="\\t";
        else if(c>=32) out+=c;
    }
    return out+'"';
}
static wstring wide(const string& s) {
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),(int)s.size(),nullptr,0);
    wstring buf(n,0);
    if(n) MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),(int)s.size(),buf.data(),n);
    return buf;
}
// The project ranks a final release above the -rN builds with the same base.
using Version=array<int,4>;
static Version parseVersion(const string& version) {
    Version v={0,0,0,99};
    size_t i=0;
    for(int k=0;k<4;k++){
        size_t start=i;
        while(i<version.size() && version[i]>='0' && version[i]<='9') i++;
        if(i==start || i-start>6 || (i-start>1 && version[start]=='0'))return {-1};
        v[k]=atoi(version.c_str()+start);
        if(k<2){if(i>=version.size()||version[i++]!='.')return {-1};}
        else if(k==2){
            if(i==version.size()) break;
            if(version.compare(i,2,"-r"))return {-1};
            i+=2;
        } else if(i!=version.size()||v[3]>=99)return {-1};
    }
    return v;
}
static Release parseRelease(const string& data){
    const char* json=data.c_str();
    for(auto key:{"draft","prerelease"}){
        const char* flag=j_find(json,key,nullptr);
        if(!flag||strncmp(flag,"false",5)) return {};
    }
    string tag=field(json,"tag_name");
    if(tag.empty()||tag.front()!='v'||parseVersion(tag.substr(1))[0]<0)return {};
    Release out;
    out.version=tag.substr(1);
    out.notes=field(json,"body");
    const char* p=j_find(json,"assets",nullptr);
    if(!p||*p!='[')return {};
    p=j_skip_ws(p+1);
    while(*p=='{'){
        string name=field(p,"name"),digest=field(p,"digest");
        const char *number=j_find(p,"size",nullptr);
        auto size=number?strtoull(number,nullptr,10):0;
        for(int i=0;i<2;i++){
            if(name!=(i?"kitewifi-setup-":"kitewifi-")+out.version+".exe")continue;
            if(field(p,"state")!="uploaded"||field(p,"browser_download_url")!=base+tag+"/"+name||
               !size||size>maxPackage||digest.size()!=71||digest.compare(0,7,"sha256:")||
               digest.find_first_not_of("0123456789abcdef",7)!=string::npos) continue;
            out.files[i]={name,digest.substr(7),(size_t)size};
        }
        p=j_skip_ws(j_skip_value(p));
        if(*p==',')p=j_skip_ws(p+1);
    }
    if(*p!=']'||(!out.files[0].size&&!out.files[1].size))return {};
    return out;
}
static bool validMirror(const string& src) {
    return src.size()>8 && src.size()<=512 && src.compare(0,8,"https://")==0 &&
        src[8]!='/' && src.find_first_of("@?#\\ \r\n\t")==string::npos &&
        src.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-.:/_~")==string::npos;
}
struct Hash {
    BCRYPT_ALG_HANDLE alg=nullptr;
    BCRYPT_HASH_HANDLE h=nullptr;
    Hash(){
        if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0)
            BCryptCreateHash(alg,&h,nullptr,0,nullptr,0,0);
    }
    bool append(BYTE* data,DWORD n){return h && BCryptHashData(h,data,n,0)>=0;}
    string finish(){
        BYTE digest[32];
        if(!h||BCryptFinishHash(h,digest,sizeof digest,0)<0)return {};
        const char* hex="0123456789abcdef";
        string result;
        for(BYTE c:digest){result+=hex[c>>4];result+=hex[c&15];}
        return result;
    }
    ~Hash(){if(h)BCryptDestroyHash(h);if(alg)BCryptCloseAlgorithmProvider(alg,0);}
};
struct Internet {
    HINTERNET h;
    ~Internet(){if(h) WinHttpCloseHandle(h);}
};
struct Status {
    Release release;
    string phase="idle",message,source,file;
    bool cached=false;
    size_t bytes=0,total=0;
    ULONGLONG started=0;
    bool busy()const{return phase=="checking"||phase=="downloading";}
};
static Status state;
static mutex guard;
static atomic<bool> canceled;
static bool installed(){
    wchar_t folder[MAX_PATH]={},exe[MAX_PATH]={};
    DWORD n=sizeof folder;
    if(RegGetValueW(HKEY_LOCAL_MACHINE,L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\kwifi",
        L"InstallLocation",RRF_RT_REG_SZ,nullptr,folder,&n)!=ERROR_SUCCESS)return false;
    GetModuleFileNameW(nullptr,exe,MAX_PATH);
    wchar_t *tail=wcsrchr(exe,L'\\');
    if(tail)*tail=0;
    return !_wcsicmp(folder,exe);
}
static string output(){
    string json="{\"ok\":true,\"current\":"+quote(APP_VERSION)+",\"installed\":"+(installed()?"true":"false")+
        ",\"phase\":"+quote(state.phase)+",\"message\":"+quote(state.message)+",\"file\":"+quote(state.file)+
        ",\"source\":"+quote(state.source)+",\"bytes\":"+to_string(state.bytes)+",\"total\":"+to_string(state.total)+
        ",\"speed\":"+to_string(state.bytes*1000/max<ULONGLONG>(1,GetTickCount64()-state.started))+
        ",\"cached\":"+(state.cached?"true":"false")+",\"latest\":"+quote(state.release.version)+
        ",\"newer\":"+(parseVersion(state.release.version)>parseVersion(APP_VERSION)?"true":"false")+
        ",\"notes\":"+quote(state.release.notes)+",\"files\":[";
    for(auto& f:state.release.files){
        if(json.back()!='[')json+=',';
        json+="{\"name\":"+quote(f.name)+",\"size\":"+to_string(f.size)+"}";
    }
    return json+"]}";
}
static string receive(const string& url,string* manifest,FILE* dest,const Asset& file){
    wstring w=wide(url);
    URL_COMPONENTS parts{};parts.dwStructSize=sizeof parts;
    parts.dwHostNameLength=parts.dwUrlPathLength=parts.dwExtraInfoLength=1;
    if(!WinHttpCrackUrl(w.c_str(),0,0,&parts)||parts.nScheme!=INTERNET_SCHEME_HTTPS||!parts.dwHostNameLength)
        return "无效的 HTTPS 地址";
    wstring host(parts.lpszHostName,parts.dwHostNameLength),path(parts.lpszUrlPath,parts.dwUrlPathLength);
    Internet session{WinHttpOpen(L"kitewifi-updater",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,nullptr,nullptr,0)};
    if(!session.h)return "网络初始化失败";
    WinHttpSetTimeouts(session.h,6000,7000,9000,15000);
    Internet connection{WinHttpConnect(session.h,host.c_str(),parts.nPort,0)};
    if(!connection.h)return "连接失败";
    Internet req{WinHttpOpenRequest(connection.h,L"GET",path.c_str(),nullptr,nullptr,nullptr,WINHTTP_FLAG_SECURE)};
    if(!req.h)return "创建请求失败";
    DWORD flags=WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION;
    if(manifest)flags|=WINHTTP_DISABLE_REDIRECTS;
    if(!WinHttpSetOption(req.h,WINHTTP_OPTION_DISABLE_FEATURE,&flags,sizeof flags)||
       !WinHttpSendRequest(req.h,nullptr,0,nullptr,0,0,0)||!WinHttpReceiveResponse(req.h,nullptr))
        return "连接失败或超时 ("+to_string(GetLastError())+")";
    DWORD status=0,len=sizeof status;
    if(!WinHttpQueryHeaders(req.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&status,&len,nullptr)||status!=200)
        return "HTTP "+to_string(status);
    Hash hash;
    BYTE chunk[65536];size_t sum=0;
    while(!canceled){
        DWORD n=0;
        if(!WinHttpReadData(req.h,chunk,sizeof chunk,&n))return "读取数据失败";
        if(!n)break;
        sum+=n;
        if(sum>(manifest?maxManifest:file.size))return "数据超过预期大小";
        if(manifest)manifest->append((char*)chunk,n);
        else{
            if(fwrite(chunk,1,n,dest)!=n || !hash.append(chunk,n))return "写入或计算摘要失败";
            lock_guard<mutex> lock(guard);
            state.bytes=sum;
        }
    }
    if(canceled)return "已取消";
    if(!manifest && (sum!=file.size || hash.finish()!=file.sha))return "文件大小或 SHA-256 校验失败";
    return {};
}
// Cache only validated official responses, protected for this Windows user.
static string cache(const wstring& dir,const string& raw={}){
    wstring path=dir+L"\\github-latest.dat";
    DATA_BLOB output{},input{};
    if(!raw.empty()){
        input={(DWORD)raw.size(),(BYTE*)raw.data()};
        if(CryptProtectData(&input,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&output)){
            wstring tmp=path+L".tmp";
            HANDLE h=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
            if(h!=INVALID_HANDLE_VALUE){
                DWORD n=0;
                bool ok=WriteFile(h,output.pbData,output.cbData,&n,nullptr)&&n==output.cbData;
                CloseHandle(h);
                if(ok)MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING);
            }
            LocalFree(output.pbData);
        }
        return {};
    }
    FILE* f=_wfopen(path.c_str(),L"rb");
    if(!f)return {};
    vector<BYTE> bytes(maxManifest+4096);
    size_t n=fread(bytes.data(),1,bytes.size(),f);
    fclose(f);
    input={(DWORD)n,bytes.data()};
    if(!CryptUnprotectData(&input,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&output))return {};
    string result((char*)output.pbData,output.cbData);
    LocalFree(output.pbData);
    return result;
}

static void finish(string error){
    lock_guard<mutex> lock(guard);
    state.phase=canceled?"canceled":error.empty()?"ready":"error";
    state.message=canceled?"操作已取消":error.empty()?"下载完成，SHA-256 校验通过":error;
}
static void check(wstring dir){
    string raw,err=receive(api,&raw,nullptr,{});
    Release release;
    if(err.empty()){
        release=parseRelease(raw);
        if(release.version.empty())err="未找到带可信摘要的正式版";
        else cache(dir,raw);
    }
    if(!err.empty()&&!canceled)release=parseRelease(cache(dir));
    lock_guard<mutex> lock(guard);
    state.release=release;
    state.cached=!err.empty()&&!release.version.empty();
    state.phase=canceled?"canceled":release.version.empty()?"error":"checked";
    state.message=canceled?"检查已取消":state.cached?"检查失败，显示上次验证的版本":err;
}
static void download(wstring dir,Asset asset,string version,vector<string> sources){
    CreateDirectoryW(dir.c_str(),nullptr);
    wstring final=dir+L"\\"+wide(asset.name);
    wstring tmp=final+L".part";
    string err;
    for(auto& prefix:sources){
        if(canceled)break;
        {
            lock_guard<mutex> lock(guard);
            state.bytes=0;state.started=GetTickCount64();
            state.source=prefix.empty()?"GitHub":prefix;
            state.message=err.empty()?"下载中":err+"，切换下载源";
        }
        FILE* f=_wfopen(tmp.c_str(),L"wb");
        if(!f){err="无法写入更新目录";break;}
        err=receive(prefix+base+"v"+version+"/"+asset.name,nullptr,f,asset);
        if(fclose(f)!=0)err="写入更新包失败";
        if(err.empty()&&!canceled){
            if(MoveFileExW(tmp.c_str(),final.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){
                finish({});return;
            }
            err="保存失败，请检查文件是否被占用";
            break;
        }
        DeleteFileW(tmp.c_str());
    }
    DeleteFileW(tmp.c_str());
    finish(err);
}
static bool verifiedSetup(HANDLE h,const Asset& file){
    if(h==INVALID_HANDLE_VALUE || !file.size)return false;
    Hash hash;
    BYTE buf[65536];
    size_t total=0;
    for(;;){
        DWORD n=0;
        if(!ReadFile(h,buf,sizeof buf,&n,nullptr))return false;
        if(!n)break;
        total+=n;
        if(total>file.size || !hash.append(buf,n))return false;
    }
    return total==file.size && hash.finish()==file.sha;
}
static string dispatch(const wstring& root,const char* body){
    unique_lock<mutex> lock(guard);
    const string op=field(body,"action");
    const wstring dir=root+L"\\updates";
    if(op=="cancel" && state.busy())canceled=true;
    else if(op=="install"){
        const Asset setup=state.release.files[1];
        if(state.phase!="ready" || !setup.size || state.file!=setup.name ||
           field(body,"version")!=state.release.version)
            return R"({"error":"请先下载对应版本的安装包"})";
        const wstring path=dir+L"\\"+wide(setup.name);
        HANDLE h=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                             FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        if(!verifiedSetup(h,setup)){
            if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);
            state.phase="error";
            state.message="安装包丢失或内容已变化，请重新下载";
            return output();
        }
        lock.unlock();
        auto result=(INT_PTR)ShellExecuteW(nullptr,L"open",path.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
        CloseHandle(h);
        lock.lock();
        if(result<=32)return R"({"error":"未启动安装，请重试或打开下载目录"})";
    }else if(op=="folder" && state.phase=="ready"){
        if((INT_PTR)ShellExecuteW(nullptr,L"open",dir.c_str(),nullptr,nullptr,SW_SHOWNORMAL)<=32)
            return R"({"error":"无法打开更新目录"})";
    }else if(!state.busy() && op=="check"){
        canceled=false;state=Status{};state.phase="checking";
        thread(check,root).detach();
    }else if(!state.busy() && op=="download"){
        const auto& r=state.release;
        int kind=j_get_int(body,"kind",-1);
        if(kind<0||kind>1||field(body,"version")!=r.version||parseVersion(r.version)<=parseVersion(APP_VERSION)||!r.files[kind].size)
            return R"({"error":"没有可下载的新版本，请重新检查"})";
        int source=j_get_int(body,"source",-1);
        vector<string> sources;
        if(source==0)sources.assign(begin(mirrors),end(mirrors));
        else if(source>=1 && source<=3)sources.push_back(mirrors[source-1]);
        else if(source==4){
            string mirror=field(body,"mirror");
            if(!validMirror(mirror))return R"({"error":"请输入无凭据、参数或片段的 HTTPS 镜像前缀"})";
            if(mirror.back()!='/')mirror+='/';
            sources.push_back(mirror);
        }else return R"({"error":"请选择下载源"})";
        canceled=false;state.phase="downloading";state.message="准备下载";
        state.file=r.files[kind].name;state.total=r.files[kind].size;state.bytes=0;
        state.source.clear();state.started=GetTickCount64();
        thread(download,dir,r.files[kind],r.version,sources).detach();
    }
    return output();
}
}
extern "C" char* kwifi_updates(const wchar_t* dir,const char* body){
    return _strdup(updates::dispatch(dir,body).c_str());
}
