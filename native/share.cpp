#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <compressapi.h>
#include <bcrypt.h>
#include <vector>
#include <shlobj.h>
#include <algorithm>
#include <string>
#include <mutex>
#include <cstring>
#include <cstdio>
#include "json_scan.h"
extern "C" const unsigned char share_start[],share_end[];
namespace {
using namespace std;
mutex gate;
HANDLE child,input,output;
string folder;
string quoted(const string& raw){
 string out="\"";
 for(unsigned char c:raw){
  if(c<32)return "\"\"";
  if(c=='"'||c=='\\')out+='\\';
  out+=c;
 }
 return out+'"';
}
void reset(){
 if(input)CloseHandle(input);
 if(output)CloseHandle(output);
 if(child){
  if(WaitForSingleObject(child,1500)==WAIT_TIMEOUT)TerminateProcess(child,1);
  CloseHandle(child);
 }
 child=input=output=nullptr;
}
bool unpack(const unsigned char *payload,size_t length,vector<BYTE>& raw){
 BYTE digest[32];
 if(length<=sizeof digest)return false;
 auto packed=const_cast<BYTE*>(payload+sizeof digest);
 length-=sizeof digest;
 DECOMPRESSOR_HANDLE decoder;
 if(!CreateDecompressor(COMPRESS_ALGORITHM_LZMS,nullptr,&decoder))return false;
 SIZE_T size=0,written=0;
 bool ok=!Decompress(decoder,packed,length,nullptr,0,&size)
   &&GetLastError()==ERROR_INSUFFICIENT_BUFFER&&size>0&&size<=MAXDWORD;
 if(ok){
  raw.resize(size);
  ok=Decompress(decoder,packed,length,raw.data(),size,&written)&&written==size;
 }
 CloseDecompressor(decoder);
 return ok&&!BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,raw.data(),(ULONG)size,digest,sizeof digest)
   &&memcmp(digest,payload,sizeof digest)==0;
}
bool extractHelper(const wstring& exe){
 vector<BYTE> raw;
 if(!unpack(share_start,share_end-share_start,raw))return false;
 DWORD size=(DWORD)raw.size(),n=0;
 HANDLE file=CreateFileW(exe.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(file==INVALID_HANDLE_VALUE)return false;
 bool ok=WriteFile(file,raw.data(),size,&n,nullptr)&&n==size;
 CloseHandle(file);
 return ok;
}
bool launch(const wchar_t* dir){
 wstring exe=wstring(dir)+L"\\kwshare.exe";
 if(!extractHelper(exe))return false;
 SECURITY_ATTRIBUTES sa{sizeof sa,nullptr,TRUE};
 HANDLE reader=nullptr,writer=nullptr;
 STARTUPINFOW si{};si.cb=sizeof si;si.dwFlags=STARTF_USESTDHANDLES;
 PROCESS_INFORMATION pi{};
 if(CreatePipe(&reader,&input,&sa,0)&&CreatePipe(&output,&writer,&sa,0)
    &&SetHandleInformation(input,HANDLE_FLAG_INHERIT,0)&&SetHandleInformation(output,HANDLE_FLAG_INHERIT,0)){
  si.hStdInput=reader;si.hStdOutput=writer;si.hStdError=nullptr;
  wstring args=L"\""+exe+L"\" --remember";
  if(CreateProcessW(exe.c_str(),args.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,dir,&si,&pi)){
   child=pi.hProcess;CloseHandle(pi.hThread);
  }
 }
 if(reader)CloseHandle(reader);
 if(writer)CloseHandle(writer);
 if(!child)reset();
 return child!=nullptr;
}
string request(const wchar_t* dir,const char* body){
 char action[24]={},address[64]={},password[513]={};
 j_get_str(body,"action",action,sizeof action);
 if(!strcmp(action,"choose")){
  HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
  wchar_t display[MAX_PATH]={};
  BROWSEINFOW b{};b.pszDisplayName=display;b.lpszTitle=L"选择要在局域网中共享的文件夹";b.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE;
  auto p=SHBrowseForFolderW(&b);
  wchar_t path[MAX_PATH]={};
  bool chosen=p&&SHGetPathFromIDListW(p,path);
  CoTaskMemFree(p);if(SUCCEEDED(hr))CoUninitialize();
  if(chosen){
   if(path[1]!=':'||!path[3]||GetDriveTypeW((wstring(path,3)).c_str())==DRIVE_REMOTE)
     return R"({"error":"请选择本地磁盘中的子目录"})";
   char buf[4*MAX_PATH]={};
   WideCharToMultiByte(CP_UTF8,0,path,-1,buf,sizeof buf,nullptr,nullptr);
   lock_guard<mutex> lock(gate);folder=buf;
  }
 }
 lock_guard<mutex> lock(gate);
 if(!strcmp(action,"stop")){reset();return R"({"ok":true,"stopped":true})";}
 if(child&&WaitForSingleObject(child,0)!=WAIT_TIMEOUT)reset();
 if(!child&&!launch(dir))return R"({"error":"无法启动分享组件，请检查目录权限"})";
 string msg=!strcmp(action,"status")?R"({"Action":"status"})":"{}";
 if(!strcmp(action,"start")){
  j_get_str(body,"address",address,sizeof address);
  j_get_str(body,"password",password,sizeof password);
  char mode[16]={},drives[30]={},exclude[4096]={};
  j_get_str(body,"mode",mode,sizeof mode);
  j_get_str(body,"drives",drives,sizeof drives);
  j_get_str(body,"exclude",exclude,sizeof exclude);
  bool multi=!strcmp(mode,"drives")||!strcmp(mode,"all");
  if((!multi&&folder.empty())||!address[0])return R"({"error":"请选择文件夹和网卡"})";
  if(multi){
   if(strlen(password)<6)return R"({"error":"磁盘分享需要至少 6 位临时密码"})";
   if(strlen(exclude)>=sizeof(exclude)-1 || (exclude[0]&&quoted(exclude)=="\"\""))return R"({"error":"排除目录格式错误或过长"})";
   if(MessageBoxW(nullptr,!strcmp(mode,"all")?L"即将分享所有可用本地磁盘。访客可查看和下载个人文件。确认已排除私密目录并使用可信网络？":L"即将分享选定的本地磁盘，访客可查看和下载其中的个人文件。确认继续？",L"kitewifi · 确认磁盘分享",MB_ICONWARNING|MB_YESNO|MB_DEFBUTTON2|MB_SETFOREGROUND)!=IDYES)
    return R"({"error":"已取消磁盘分享"})";
  }
  if(quoted(password)=="\"\""&&password[0])return R"({"error":"访问密码不能包含控制字符"})";
  const char *end=nullptr,*flag=j_find(body,"upload",&end);
  bool upload=flag&&end==flag+1&&*flag=='1';
  msg="{\"Action\":\"start\",\"Mode\":"+quoted(mode[0]?mode:"folder")+",\"Drives\":"+quoted(drives)+",\"Exclude\":"+quoted(exclude)+",\"Folder\":"+quoted(folder)+",\"Address\":"+quoted(address)+
    ",\"Custom\":"+(j_get_int(body,"custom",0)?"true":"false")+
    ",\"Password\":"+quoted(password)+",\"Upload\":"+(upload?"true":"false")+
    ",\"Generated\":"+(j_get_int(body,"generated",0)?"true":"false")+
    ",\"IncludePassword\":"+(j_get_int(body,"includePassword",0)?"true":"false")+
    ",\"DurationSeconds\":"+to_string(j_get_int(body,"durationSeconds",0))+"}";
 }
 msg+='\n';
 DWORD n=0;
 string data;
 if(WriteFile(input,msg.data(),(DWORD)msg.size(),&n,nullptr)&&n==msg.size()){
  auto deadline=GetTickCount64()+5000;
  while(GetTickCount64()<deadline&&data.size()<262144){
   DWORD avail=0;
   if(!PeekNamedPipe(output,nullptr,0,nullptr,&avail,nullptr))break;
   if(!avail){Sleep(10);continue;}
   char buf[4096];
   if(!ReadFile(output,buf,min<DWORD>(avail,sizeof buf),&n,nullptr)||!n)break;
   data.append(buf,n);
   if(data.back()=='\n'&&data.front()=='{'){
    const char* last=j_find(data.c_str(),"last",nullptr);
    if(folder.empty()&&last){
     char saved[4*MAX_PATH]={};
     j_get_str(last,"Folder",saved,sizeof saved);
     wchar_t path[MAX_PATH]={};
     if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,saved,-1,path,MAX_PATH)
        &&path[1]==':'&&path[2]=='\\'&&path[3]&&GetDriveTypeW(wstring(path,3).c_str())!=DRIVE_REMOTE
        &&GetFileAttributesW(path)!=INVALID_FILE_ATTRIBUTES)folder=saved;
    }
    return "{\"chosen\":"+quoted(folder)+","+data.substr(1);
   }
  }
 }
 reset();return R"({"error":"分享组件无响应，已停止分享"})";
}
}
extern "C" char* kw_share(const wchar_t* dir,const char* body){return _strdup(request(dir,body).c_str());}
extern "C" void kw_share_stop(){std::lock_guard<std::mutex> lock(gate);reset();}
