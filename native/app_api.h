#pragma once
#include <shellapi.h>
/* Included by server.c after the HTTP and helper primitives. */
static void app_utf(sb *b,const wchar_t *path) {
    char utf[APP_PATH*4];
    if (!WideCharToMultiByte(CP_UTF8,0,path,-1,utf,sizeof utf,NULL,NULL)) utf[0]=0;
    sb_json_str(b,utf);
}
static void app_json(sb *b,const AppPolicy *p) {
    sb_putf(b,"{\"revision\":%u,\"enabled\":%d,\"up\":%.9g,\"down\":%.9g,\"rules\":[",
            p->revision,p->enabled,p->up,p->down);
    for (int i=0;i<p->count;i++) {
        const AppRule *r=&p->rules[i];
        sb_puts(b,i?",{\"path\":" : "{\"path\":"); app_utf(b,r->path);
        sb_putf(b,",\"up\":%.9g,\"down\":%.9g,\"priority\":%d,\"block\":%d}",
            r->up,r->down,r->priority,r->block);
    }
    sb_puts(b,"]}");
}
/* Descriptive data is never sent to the packet helper. */
typedef struct {
    wchar_t path[APP_PATH];
    char note[513];
    int favorite;
} AppProfile;
static AppProfile profiles[1024];
static int profileCount;
static wchar_t profileFile[MAX_PATH*2];

static int profile_index(const wchar_t *path) {
    for(int i=0;i<profileCount;i++) if(!_wcsicmp(profiles[i].path,path)) return i;
    return -1;
}
static int profile_parse(const char *json, AppProfile *p) {
    char path[APP_PATH*4],note[514];
    j_get_str(json,"path",path,sizeof path);
    j_get_str(json,"note",note,sizeof note);
    p->favorite=j_get_int(json,"favorite",-1);
    if (!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,path,-1,p->path,APP_PATH)
        || !app_allowed(p->path) || strlen(note)>=sizeof p->note ||
        (p->favorite!=0 && p->favorite!=1)) return 0;
    for(const unsigned char *s=(const unsigned char*)note;*s;s++) if(*s<32) return 0;
    strcpy(p->note,note);
    return 1;
}
static void profile_load(void) {
    swprintf(profileFile,MAX_PATH*2,L"%ls\\app-profiles.json",g_dataDir);
    FILE *file=_wfopen(profileFile,L"rb");
    if(!file) return;
    char line[APP_PATH*6];
    while(fgets(line,sizeof line,file) && profileCount<1024) {
        const char *p=j_skip_ws(line);
        if(*p==',') p++;
        if(*p=='{' && profile_parse(p,&profiles[profileCount])) profileCount++;
    }
    fclose(file);
}
static void profiles_json(sb *b) {
    sb_puts(b,"[\n");
    for(int i=0;i<profileCount;i++){
        sb_puts(b,i?",{\"path\":" : "{\"path\":");
        app_utf(b,profiles[i].path);
        sb_puts(b,",\"note\":"); sb_json_str(b,profiles[i].note);
        sb_putf(b,",\"favorite\":%d}\n",profiles[i].favorite);
    }
    sb_putc(b,']');
}
static int profile_edit(const char *body) {
    AppProfile next={0}, old={0};
    if (!profile_parse(body,&next)) return 0;
    int i=profile_index(next.path),before=profileCount;
    if(i<0) {
        wchar_t actual[APP_PATH];
        if (app_find(&apps,next.path)<0 && (!app_path((DWORD)j_get_int(body,"pid",0),actual)
            || _wcsicmp(actual,next.path))) return 0;
        if(profileCount>=1024) return 0;
        i=profileCount++;
    } else old=profiles[i];
    if(!next.favorite && !next.note[0]) profiles[i]=profiles[--profileCount];
    else profiles[i]=next;
    sb b; sb_init(&b,2048); profiles_json(&b);
    int ok=app_write(profileFile,b.p,(DWORD)b.len);
    sb_free(&b);
    if(!ok){profileCount=before;profiles[i]=old;}
    return ok;
}
static int app_edit(AppPolicy *p,const char *body) {
    char action[24];
    j_get_str(body,"action",action,sizeof action);
    if (!strcmp(action,"restoreAll")) {
        if ((unsigned)j_get_int(body,"revision",-1)!=p->revision) return 0;
        for(int i=0;i<p->count;i++) p->rules[i].block=0;
        return 1;
    }
    if (!strcmp(action,"settings")) {
        p->up=app_number(body,"up"); p->down=app_number(body,"down");
        double enabled=app_number(body,"enabled");
        p->enabled=(int)enabled;
        return p->up>=0 && p->down>=0 && (enabled==0 || enabled==1);
    }
    AppRule rule={0};
    if (!app_parse(body,&rule)) return 0;
    int i=app_find(p,rule.path);
    if (!strcmp(action,"delete")) {
        if (i>=0) p->rules[i]=p->rules[--p->count];
        return 1;
    }
    if (strcmp(action,"rule")) return 0;
    if (i<0) {
        wchar_t actual[APP_PATH];
        DWORD pid=(DWORD)j_get_int(body,"pid",0);
        if (p->count>=APP_RULES || (profile_index(rule.path)<0 &&
            (!app_path(pid,actual) || _wcsicmp(rule.path,actual)))) return 0;
        i=p->count++;
    }
    p->rules[i]=rule;
    return 1;
}
static void app_list(sb *b) {
    HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    PROCESSENTRY32W entry={.dwSize=sizeof entry};
    int comma=0;
    if (snap==INVALID_HANDLE_VALUE) return;
    if (Process32FirstW(snap,&entry)) do {
        wchar_t path[APP_PATH];
        if (!app_path(entry.th32ProcessID,path)) continue;
        sb_putf(b,"%s{\"pid\":%lu,\"path\":",comma?",":"",entry.th32ProcessID);
        app_utf(b,path); sb_putc(b,'}'); comma=1;
    } while (Process32NextW(snap,&entry));
    CloseHandle(snap);
}
/* Icons are resolved by live PID, never by a client-supplied file name. */
static void api_app_icon(SOCKET s,const char *body) {
    wchar_t path[APP_PATH];
    HICON icon=NULL;
    int ok=0;
    BYTE result[24*24*4]={0};
    if (app_path((DWORD)j_get_int(body,"pid",0),path)) {
        wchar_t drive[]={path[0],L':',L'\\',0};
        if (GetDriveTypeW(drive)==DRIVE_FIXED) ExtractIconExW(path,0,&icon,NULL,1);
    }
    if (icon) {
        BITMAPINFO info={0};
        info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth=24; info.bmiHeader.biHeight=-24;
        info.bmiHeader.biPlanes=1; info.bmiHeader.biBitCount=32;
        BYTE *pixels=NULL;
        HDC dc=CreateCompatibleDC(NULL);
        HBITMAP bmp=CreateDIBSection(dc,&info,DIB_RGB_COLORS,(void**)&pixels,NULL,0);
        if (dc && bmp && pixels) {
            HGDIOBJ saved=SelectObject(dc,bmp);
            memset(pixels,0,sizeof result);
            if (DrawIconEx(dc,0,0,icon,24,24,0,NULL,DI_NORMAL)) {
                GdiFlush();
                for (size_t i=0;i<sizeof result;i+=4) {
                    if (pixels[i+3]) ok=1;
                    result[i]=pixels[i+2];result[i+1]=pixels[i+1];
                    result[i+2]=pixels[i];result[i+3]=pixels[i+3];
                }
            }
            SelectObject(dc,saved);
        }
        if (bmp) DeleteObject(bmp);
        if (dc) DeleteDC(dc);
        DestroyIcon(icon);
    }
    http_send(s,200,"application/octet-stream",result,ok?sizeof result:0);
}
static void api_apps(SOCKET s,const char *body) {
    sb b; sb_init(&b,4096);
    EnterCriticalSection(&S.cs);
    char action[24];
    j_get_str(body,"action",action,sizeof action);
    if (!strcmp(action,"profile")) {
        if (!profile_edit(body)) {
            LeaveCriticalSection(&S.cs);
            sb_free(&b);
            http_json(s,400,"{\"error\":\"备注或收藏未保存，请检查应用路径、备注长度和目录权限。\"}");
            return;
        }
    } else if (j_find(body,"action",NULL)) {
        AppPolicy *next=(AppPolicy*)malloc(sizeof apps);
        int ok=0;
        if (next && kwifi_is_admin()) {
            *next=apps;
            if (app_edit(next,body)) {
                next->revision=apps.revision>=INT_MAX ? 1 : apps.revision+1;
                app_json(&b,next);
                ok=app_write(appFile,b.p,(DWORD)b.len);
                if (ok) apps=*next;
                b.len=0; b.p[0]=0;
            }
        }
        free(next);
        if (!ok) {
            LeaveCriticalSection(&S.cs);
            sb_free(&b);
            http_json(s,400,"{\"error\":\"未保存。请检查管理员权限、进程是否仍在运行及限速范围（最多 256 条）。\"}");
            return;
        }
        helper_write_conf(S.psData);
        if (dataplane_needed()) helper_start(); else helper_stop();
    }
    sb_puts(&b,"{\"ok\":true,\"policy\":"); app_json(&b,&apps);
    sb_puts(&b,",\"profiles\":"); profiles_json(&b);
    DWORD pid=helper_alive()?g_helperPid:0;
    unsigned rev=apps.revision;
    LeaveCriticalSection(&S.cs);
    sb_putf(&b,",\"admin\":%s,\"processes\":[",kwifi_is_admin()?"true":"false");
    app_list(&b);
    sb_puts(&b,"],\"traffic\":[");
    wchar_t path[MAX_PATH*2];
    swprintf(path,MAX_PATH*2,L"%ls\\app-traffic.bin",g_dataDir);
    HANDLE h=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,0,NULL);
    AppReport *report=(AppReport*)calloc(1,sizeof(AppReport));
    DWORD n=0;
    int fresh=h!=INVALID_HANDLE_VALUE && report && ReadFile(h,report,sizeof *report,&n,NULL)
        && n>=offsetof(AppReport,rows) && report->count<=APP_STATS &&
        n==offsetof(AppReport,rows)+report->count*sizeof(AppTraffic) && pid && report->pid==pid &&
        GetTickCount64()-report->tick<4000 && report->revision==rev;
    if (h!=INVALID_HANDLE_VALUE) CloseHandle(h);
    if (fresh) for (unsigned i=0;i<report->count;i++) {
        AppTraffic *a=&report->rows[i]; a->path[APP_PATH-1]=0;
        sb_puts(&b,i?",{\"path\":" : "{\"path\":"); app_utf(&b,a->path);
        sb_putf(&b,",\"up\":%llu,\"down\":%llu,\"total\":%llu}",a->rate[0],a->rate[1],a->bytes[0]+a->bytes[1]);
    }
    sb_putf(&b,"],\"fresh\":%s,\"errorCode\":%lu,\"unknown\":%llu,\"dropped\":%llu}",
        fresh?"true":"false",fresh?report->error:0UL,fresh?report->unknown:0ULL,fresh?report->lost:0ULL);
    free(report);
    http_json(s,200,b.p);
    sb_free(&b);
}
