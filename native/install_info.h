#pragma once
#include <windows.h>
#include <winver.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include "version.h"

#define UNINST_REG_KEY L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\kwifi"
#define KW_WIDE_IMPL(x) L##x
#define KW_WIDE(x) KW_WIDE_IMPL(x)
#define KW_INSTALLED_NO_LAUNCH 10

typedef enum { KW_ABSENT, KW_REPAIR, KW_OLDER, KW_CURRENT, KW_NEWER } install_kind;
typedef struct {
    install_kind kind;
    wchar_t path[MAX_PATH*2];
    wchar_t version[64];
} install_info;

/* The pre-1.6.2 fixed version packed four bytes into one DWORD. The
   FileVersion string is correct in both old and new builds. */
static BOOL kw_version(const wchar_t *s, ULONGLONG *out, wchar_t *label)
{
    unsigned v[4]={0};
    for(int i=0;i<4;i++){
        if(*s<L'0'||*s>L'9')return FALSE;
        do{
            v[i]=v[i]*10+(*s++-L'0');
            if(v[i]>65535)return FALSE;
        }while(*s>=L'0'&&*s<=L'9');
        if(i==3 || (i==2 && !*s))break;
        if(i==2 && s[0]==L'-' && s[1]==L'r')s+=2;
        else if(*s++!=L'.')return FALSE;
    }
    if(*s)return FALSE;
    *out=((ULONGLONG)v[0]<<48)|((ULONGLONG)v[1]<<32)|((ULONGLONG)v[2]<<16)|(v[3]?v[3]:65535);
    if(label) {
        if(v[3])swprintf(label,64,L"%u.%u.%u-r%u",v[0],v[1],v[2],v[3]);
        else swprintf(label,64,L"%u.%u.%u",v[0],v[1],v[2]);
    }
    return TRUE;
}

static install_kind kw_inspect_exe(const wchar_t *path, wchar_t *label)
{
    DWORD ignored=0, size=GetFileVersionInfoSizeW(path,&ignored);
    if(!size)return KW_REPAIR;
    void *data=malloc(size);
    if(!data)return KW_REPAIR;
    install_kind kind=KW_REPAIR;
    wchar_t *name=NULL,*text=NULL;
    UINT n=0;
    ULONGLONG current,found;
    if(GetFileVersionInfoW(path,0,size,data) &&
       VerQueryValueW(data,L"\\StringFileInfo\\040904b0\\InternalName",(LPVOID*)&name,&n) &&
       !_wcsicmp(name,L"kitewifi") &&
       VerQueryValueW(data,L"\\StringFileInfo\\040904b0\\FileVersion",(LPVOID*)&text,&n) &&
       kw_version(text,&found,label) && kw_version(KW_WIDE(APP_VERSION),&current,NULL))
        kind=found<current?KW_OLDER:found>current?KW_NEWER:KW_CURRENT;
    free(data);
    return kind;
}

static install_info kw_install_info(void)
{
    install_info info={0};
    wchar_t dir[MAX_PATH]={0},uninstaller[MAX_PATH*2];
    DWORD bytes=sizeof dir;
    LSTATUS rc=RegGetValueW(HKEY_LOCAL_MACHINE,UNINST_REG_KEY,L"InstallLocation",
                            RRF_RT_REG_SZ,NULL,dir,&bytes);
    if(rc==ERROR_FILE_NOT_FOUND)return info;
    info.kind=KW_REPAIR;
    if(rc!=ERROR_SUCCESS || !dir[0] || dir[1]!=L':' || dir[2]!=L'\\')return info;
    swprintf(info.path,MAX_PATH*2,L"%ls\\kitewifi.exe",dir);
    swprintf(uninstaller,MAX_PATH*2,L"%ls\\uninstall.exe",dir);
    info.kind=kw_inspect_exe(info.path,info.version);
    if(info.kind==KW_CURRENT && GetFileAttributesW(uninstaller)==INVALID_FILE_ATTRIBUTES)
        info.kind=KW_REPAIR;
    return info;
}
