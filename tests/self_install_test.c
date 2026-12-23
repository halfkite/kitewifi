/* Exercise the embedded installer against the actual portable binary without
   requesting elevation, writing the registry, or touching shell shortcuts. */
#include <winsock2.h>
#include <windows.h>
#include <assert.h>
#include <stdio.h>
static DWORD fixture_source(HMODULE mod,LPWSTR out,DWORD size) {
    (void)mod;
    return GetFullPathNameW(L"kitewifi.exe",size,out,NULL);
}
#define GetModuleFileNameW fixture_source
#define KW_SELF_SETUP
#include "../native/setup.c"

int wmain(int argc,wchar_t **argv) {
    setvbuf(stdout,NULL,_IONBF,0);
    assert(argc==3);
    setup_opts opt={0};
    opt.noReg=1;
    assert(GetFullPathNameW(argv[1],MAX_PATH,opt.installDir,NULL)<MAX_PATH);
    assert(CreateDirectoryW(opt.installDir,NULL));
    wchar_t path[MAX_PATH*2],version[64],err[512]={0};
    swprintf(path,MAX_PATH*2,L"%ls\\kitewifi.exe",opt.installDir);
    assert(kw_inspect_exe(path,NULL)==KW_REPAIR);
    assert(kw_inspect_exe(L"kitewifi-setup.exe",NULL)==KW_REPAIR);
    assert(kw_inspect_exe(L"kitewifi.exe",version)==KW_CURRENT);
    assert(!wcscmp(version,KW_WIDE(APP_VERSION)));
    assert(CopyFileW(argv[2],path,TRUE));
    assert(kw_inspect_exe(path,version)==KW_OLDER);
    assert(perform_install(&opt,err,512)==0);
    assert(kw_inspect_exe(path,NULL)==KW_CURRENT);
    assert(setupResult==KW_INSTALLED_NO_LAUNCH);
    assert(CopyFileW(L"builds\\future-test.exe",path,FALSE));
    assert(kw_inspect_exe(path,NULL)==KW_NEWER);
    assert(perform_install(&opt,err,512)!=0);
    assert(kw_inspect_exe(path,NULL)==KW_NEWER);
    ULONGLONG a,b;
    assert(kw_version(L"1.10.0",&a,NULL)&&kw_version(L"1.9.99",&b,NULL)&&a>b);
    assert(!kw_version(L"1.2.x",&a,NULL));
    puts("PASS: missing, invalid, legacy upgrade, current, offline install, downgrade refused");
    return 0;
}
