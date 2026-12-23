#pragma once
#include <math.h>
#include "json_scan.h"

#define APP_PATH 1024
#define APP_RULES 256
#define APP_STATS 1024
#define APP_MAX_MBPS 100000
typedef struct {
    wchar_t path[APP_PATH];
    double up, down;
    int priority, block;
} AppRule;
typedef struct {
    unsigned revision;
    int enabled, count;
    double up, down;
    AppRule rules[APP_RULES];
} AppPolicy;
typedef struct {
    wchar_t path[APP_PATH];
    unsigned long long bytes[2], rate[2];
} AppTraffic;
typedef struct {
    DWORD pid, error;
    unsigned revision, count;
    ULONGLONG tick, unknown, lost;
    AppTraffic rows[APP_STATS];
} AppReport;

static int app_allowed(const wchar_t *path) {
    const wchar_t *name = wcsrchr(path,L'\\');
    if (!name || path[1]!=L':' || path[2]!=L'\\' || wcslen(name)<5 ||
        _wcsicmp(name+wcslen(name)-4,L".exe") || wcsstr(path,L"\\..\\") ||
        wcspbrk(path,L"/\r\n\t\"*?")) return 0;
    const wchar_t *protected_names[] = {L"kitewifi.exe",L"kwifi.exe",L"ttlfix.exe",
        L"svchost.exe",L"lsass.exe",L"csrss.exe",L"wininit.exe",L"services.exe",
        L"winlogon.exe",L"smss.exe",L"explorer.exe",L"msmpeng.exe",NULL};
    for (int i=0;protected_names[i];i++)
        if (!_wcsicmp(name+1,protected_names[i])) return 0;
    return 1;
}
static int app_path(DWORD pid, wchar_t *path) {
    if (pid<=4 || pid==GetCurrentProcessId()) return 0;
    HANDLE h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if (!h) return 0;
    DWORD n=APP_PATH;
    BOOL ok=QueryFullProcessImageNameW(h,0,path,&n);
    CloseHandle(h);
    return ok && app_allowed(path);
}
static int app_find(const AppPolicy *p, const wchar_t *path) {
    for (int i=0;i<p->count;i++) if (!_wcsicmp(p->rules[i].path,path)) return i;
    return -1;
}
static double app_number(const char *json,const char *key) {
    const char *end=NULL, *v=j_find(json,key,&end);
    if (!v || *v<'0' || *v>'9') return -1;
    char *tail=NULL;
    double x=strtod(v,&tail);
    return tail==end && isfinite(x) && x>=0 && x<=APP_MAX_MBPS && (x==0 || x>=0.001) ? x : -1;
}
static int app_parse(const char *json,AppRule *r) {
    char utf[APP_PATH*4];
    j_get_str(json,"path",utf,sizeof utf);
    if (!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,utf,-1,r->path,APP_PATH) ||
        !app_allowed(r->path)) return 0;
    r->up=app_number(json,"up");
    r->down=app_number(json,"down");
    double prio=app_number(json,"priority"), block=app_number(json,"block");
    r->priority=(int)prio;
    r->block=(int)block;
    return r->up>=0 && r->down>=0 && prio==r->priority && prio>=1 && prio<=5 && (block==0 || block==1);
}
static int app_load(const wchar_t *file,AppPolicy *p) {
    HANDLE h=CreateFileW(file,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,0,NULL);
    if (h==INVALID_HANDLE_VALUE) return 0;
    DWORD size=GetFileSize(h,NULL), n=0;
    char *buf=size<2048*1024 ? (char*)calloc(size+1,1) : NULL;
    int ok=buf && ReadFile(h,buf,size,&n,NULL) && size==n;
    CloseHandle(h);
    if (ok) {
        p->revision=(unsigned)j_get_int(buf,"revision",0);
        p->enabled=j_get_int(buf,"enabled",0);
        p->up=app_number(buf,"up"); p->down=app_number(buf,"down"); p->count=0;
        const char *v=j_find(buf,"rules",NULL);
        ok=p->revision && (p->enabled==1 || p->enabled==0) && p->up>=0 && p->down>=0 && v && *v=='[';
        if (ok) {
            v=j_skip_ws(v+1);
            while (*v!=']') {
                if (*v!='{' || p->count==APP_RULES || !app_parse(v,&p->rules[p->count])) {ok=0;break;}
                p->count++;
                v=j_skip_ws(j_skip_value(v));
                if (*v==',') v=j_skip_ws(v+1);
            }
        }
    }
    free(buf);
    return ok;
}
static int app_write(const wchar_t *file,const void *bytes,DWORD size) {
    wchar_t tmp[MAX_PATH*2];
    swprintf(tmp,MAX_PATH*2,L"%ls.tmp",file);
    HANDLE h=CreateFileW(tmp,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    if (h==INVALID_HANDLE_VALUE) return 0;
    DWORD n=0;
    BOOL ok=WriteFile(h,bytes,size,&n,NULL) && n==size;
    CloseHandle(h);
    return ok && MoveFileExW(tmp,file,MOVEFILE_REPLACE_EXISTING);
}
