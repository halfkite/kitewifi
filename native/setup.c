/*
 * setup.c - native Windows installer & uninstaller for kitewifi (kitewifi-setup.exe).
 *
 * Embeds portable kitewifi.exe inside RT_RCDATA resource #101. Supports both a clean
 * minimalist Win32 wizard and silent/automated switches:
 *   /S             silent mode (no UI or prompts)
 *   /D=<dir>       install directory (must be valid path)
 *   --no-desktop   skip desktop shortcut
 *   --no-startmenu skip Start Menu shortcuts
 *   --autostart    configure zero-prompt elevated autostart task
 *   --no-launch    do not launch kitewifi.exe after install
 *   --no-reg       skip HKLM Uninstall registry write (isolated testing)
 *   --uninstall    uninstall from /D, registry InstallLocation, or own folder
 *   --purge-data   also delete %LOCALAPPDATA%\Kwifi during uninstall
 */

#define WIN32_LEAN_AND_MEAN
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <commctrl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "version.h"
#include "install_info.h"
#include "app_identity.h"
#include <propsys.h>
#include <propkey.h>

#define PAYLOAD_RES_ID 101
#define KWIFI_TASK     L"\\KwifiAutoStart"

/* Control IDs */
#define IDC_DIR_EDIT   1001
#define IDC_BROWSE     1002
#define IDC_CHK_DESK   1003
#define IDC_CHK_MENU   1004
#define IDC_CHK_AUTO   1005
#define IDC_CHK_RUN    1006
#define IDC_STATUS     1007
#define IDC_INSTALL    1008
#define IDC_CANCEL     1009

static const GUID KW_CLSID_ShellLink = {
    0x00021401, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}
};
static const GUID KW_IID_IShellLinkW = {
    0x000214F9, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}
};
static const GUID KW_IID_IPersistFile = {
    0x0000010b, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}
};

typedef struct {
    int silent;
    int uninstall;
    int purgeData;
    int makeDesktop;
    int makeStartMenu;
    int enableAutostart;
    int launchAfter;
    int noReg;
    wchar_t installDir[MAX_PATH];
} setup_opts;

static setup_opts g_opts;
#ifdef KW_SELF_SETUP
static int setupResult = ERROR_CANCELLED;
#endif
static HINSTANCE g_inst = NULL;
static HWND g_hwnd = NULL;
static HFONT g_font = NULL;
static HFONT g_fontBold = NULL;

static void trim_trailing_slash(wchar_t *p)
{
    size_t n = wcslen(p);
    while (n > 3 && (p[n - 1] == L'\\' || p[n - 1] == L'/')) {
        p[--n] = 0;
    }
}

static void default_install_dir(wchar_t *out, size_t cch)
{
    wchar_t pf[MAX_PATH] = {0};
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_PROGRAM_FILES, NULL, 0, pf)) && pf[0]) {
        _snwprintf(out, cch, L"%s\\kitewifi", pf);
    } else {
        lstrcpynW(out, L"C:\\Program Files\\kitewifi", (int)cch);
    }
}

static BOOL load_reg_install_dir(wchar_t *out, size_t cch)
{
    HKEY k = NULL;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, UNINST_REG_KEY, 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS) {
        return FALSE;
    }
    wchar_t val[MAX_PATH] = {0};
    DWORD cb = sizeof(val), type = 0;
    LONG rc = RegQueryValueExW(k, L"InstallLocation", NULL, &type, (BYTE *)val, &cb);
    RegCloseKey(k);
    if (rc == ERROR_SUCCESS && type == REG_SZ && val[0]) {
        lstrcpynW(out, val, (int)cch);
        trim_trailing_slash(out);
        return TRUE;
    }
    return FALSE;
}

/* Stop only kitewifi.exe processes running from inside targetDir so unrelated copies stay untouched */
static void stop_running_in_dir(const wchar_t *targetDir)
{
    wchar_t wantExe[MAX_PATH * 2];
    _snwprintf(wantExe, MAX_PATH * 2, L"%s\\kitewifi.exe", targetDir);

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;

    PROCESSENTRY32W pe;
    ZeroMemory(&pe, sizeof(pe));
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, L"kitewifi.exe") != 0 &&
                _wcsicmp(pe.szExeFile, L"kwifi.exe") != 0 &&
                _wcsicmp(pe.szExeFile, L"ttlfix.exe") != 0) {
                continue;
            }
            HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE | SYNCHRONIZE,
                                   FALSE, pe.th32ProcessID);
            if (!h) continue;
            wchar_t path[MAX_PATH * 2] = {0};
            DWORD sz = MAX_PATH * 2;
            if (QueryFullProcessImageNameW(h, 0, path, &sz)) {
                size_t dlen = wcslen(targetDir);
                if (_wcsnicmp(path, targetDir, dlen) == 0 &&
                    (path[dlen] == L'\\' || _wcsicmp(path, wantExe) == 0)) {
                    TerminateProcess(h, 0);
                    WaitForSingleObject(h, 3000);
                }
            }
            CloseHandle(h);
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
}

static BOOL create_shortcut(const wchar_t *lnkPath, const wchar_t *targetExe,
                            const wchar_t *args, const wchar_t *workDir,
                            const wchar_t *desc, const wchar_t *iconPath)
{
    IShellLinkW *psl = NULL;
    HRESULT hr = CoCreateInstance(&KW_CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER,
                                  &KW_IID_IShellLinkW, (void **)&psl);
    if (FAILED(hr) || !psl) return FALSE;

    psl->lpVtbl->SetPath(psl, targetExe);
    if (args && args[0]) psl->lpVtbl->SetArguments(psl, args);
    if (workDir && workDir[0]) psl->lpVtbl->SetWorkingDirectory(psl, workDir);
    if (desc && desc[0]) psl->lpVtbl->SetDescription(psl, desc);
    if (iconPath && iconPath[0]) psl->lpVtbl->SetIconLocation(psl, iconPath, -1);
    if (!args) {
        IPropertyStore *store = NULL;
        if (SUCCEEDED(psl->lpVtbl->QueryInterface(psl, &IID_IPropertyStore, (void **)&store))) {
            PROPVARIANT value = {0};
            value.vt = VT_LPWSTR;
            value.pwszVal = KW_APP_ID;
            if (SUCCEEDED(store->lpVtbl->SetValue(store, &PKEY_AppUserModel_ID, &value)))
                store->lpVtbl->Commit(store);
            store->lpVtbl->Release(store);
        }
    }

    IPersistFile *ppf = NULL;
    hr = psl->lpVtbl->QueryInterface(psl, &KW_IID_IPersistFile, (void **)&ppf);
    BOOL ok = FALSE;
    if (SUCCEEDED(hr) && ppf) {
        hr = ppf->lpVtbl->Save(ppf, lnkPath, TRUE);
        ok = SUCCEEDED(hr);
        ppf->lpVtbl->Release(ppf);
    }
    psl->lpVtbl->Release(psl);
    if (ok) SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW, lnkPath, NULL);
    return ok;
}

static BOOL write_payload_exe(const wchar_t *destPath, DWORD *outSize)
{
#ifdef KW_SELF_SETUP
    wchar_t source[MAX_PATH], temp[MAX_PATH*2];
    WIN32_FILE_ATTRIBUTE_DATA attr;
    if (!GetModuleFileNameW(NULL,source,MAX_PATH) ||
        !GetFileAttributesExW(source,GetFileExInfoStandard,&attr)) return FALSE;
    *outSize=attr.nFileSizeLow;
    if (!_wcsicmp(source,destPath)) return TRUE;
    swprintf(temp,MAX_PATH*2,L"%ls.%lu.tmp",destPath,GetCurrentProcessId());
    if (!CopyFileW(source,temp,TRUE)) return FALSE;
    if (MoveFileExW(temp,destPath,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) return TRUE;
    DWORD error=GetLastError();
    DeleteFileW(temp);
    SetLastError(error);
    return FALSE;
#else
    HRSRC res = FindResourceW(NULL, MAKEINTRESOURCEW(PAYLOAD_RES_ID), MAKEINTRESOURCEW(10));
    if (!res) return FALSE;
    DWORD sz = SizeofResource(NULL, res);
    HGLOBAL hg = LoadResource(NULL, res);
    if (!hg || sz == 0) return FALSE;
    const void *data = LockResource(hg);
    if (!data) return FALSE;

    HANDLE h = CreateFileW(destPath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    DWORD written = 0;
    BOOL ok = WriteFile(h, data, sz, &written, NULL) && (written == sz);
    CloseHandle(h);
    if (outSize) *outSize = sz;
    return ok;
#endif
}

static void run_hidden_wait(wchar_t *cmd, DWORD timeoutMs)
{
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    ZeroMemory(&pi, sizeof(pi));
    if (CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, timeoutMs);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

static void delete_tree_recursive(const wchar_t *dir)
{
    wchar_t pattern[MAX_PATH * 2];
    _snwprintf(pattern, MAX_PATH * 2, L"%s\\*", dir);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
            wchar_t child[MAX_PATH * 2];
            _snwprintf(child, MAX_PATH * 2, L"%s\\%s", dir, fd.cFileName);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                delete_tree_recursive(child);
                RemoveDirectoryW(child);
            } else {
                SetFileAttributesW(child, FILE_ATTRIBUTE_NORMAL);
                DeleteFileW(child);
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(dir);
}

static void reg_set_str(HKEY k, const wchar_t *name, const wchar_t *val)
{
    RegSetValueExW(k, name, 0, REG_SZ, (const BYTE *)val, (DWORD)((wcslen(val) + 1) * sizeof(wchar_t)));
}

static void reg_set_dword(HKEY k, const wchar_t *name, DWORD val)
{
    RegSetValueExW(k, name, 0, REG_DWORD, (const BYTE *)&val, sizeof(val));
}

static int perform_install(const setup_opts *o, wchar_t *err, size_t errCch)
{
    if (!o->installDir[0]) {
        lstrcpynW(err, L"安装目录不能为空", (int)errCch);
        return 1;
    }

    int dirRc = SHCreateDirectoryExW(NULL, o->installDir, NULL);
    if (dirRc != ERROR_SUCCESS && dirRc != ERROR_ALREADY_EXISTS && dirRc != ERROR_FILE_EXISTS) {
        _snwprintf(err, errCch, L"无法创建安装目录 (%d)", dirRc);
        return 2;
    }

    wchar_t exeDest[MAX_PATH * 2], uninstDest[MAX_PATH * 2];
    _snwprintf(exeDest, MAX_PATH * 2, L"%s\\kitewifi.exe", o->installDir);
    _snwprintf(uninstDest, MAX_PATH * 2, L"%s\\uninstall.exe", o->installDir);

    if (kw_inspect_exe(exeDest,NULL)==KW_NEWER ||
        (!o->noReg && kw_install_info().kind==KW_NEWER)) {
        lstrcpynW(err,L"已安装更高版本，请使用新版 kitewifi。",(int)errCch);
        return 4;
    }
#ifndef KW_SELF_SETUP
    stop_running_in_dir(o->installDir);
#endif
    DWORD exeSize = 0;
    if (!write_payload_exe(exeDest, &exeSize)) {
        _snwprintf(err, errCch, L"写入 kitewifi.exe 失败 (错误 %lu)，请检查权限或关闭正在运行的程序",
                   (unsigned long)GetLastError());
        return 3;
    }

    SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW, exeDest, NULL);
    wchar_t selfPath[MAX_PATH] = {0};
    GetModuleFileNameW(NULL, selfPath, MAX_PATH);
    if (selfPath[0] && _wcsicmp(selfPath, uninstDest) != 0) {
        if (!CopyFileW(selfPath, uninstDest, FALSE)) {
            lstrcpynW(err,L"无法写入卸载程序，请检查目录权限。",(int)errCch);
            return 5;
        }
    }

    if (o->makeDesktop) {
        wchar_t desk[MAX_PATH] = {0};
        if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_COMMON_DESKTOPDIRECTORY, NULL, 0, desk)) && desk[0]) {
            wchar_t lnk[MAX_PATH * 2];
            _snwprintf(lnk, MAX_PATH * 2, L"%s\\kitewifi.lnk", desk);
            create_shortcut(lnk, exeDest, NULL, o->installDir, L"kitewifi 热点与网络工具", exeDest);
        }
    }

    if (o->makeStartMenu) {
        wchar_t progs[MAX_PATH] = {0};
        if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_COMMON_PROGRAMS, NULL, 0, progs)) && progs[0]) {
            wchar_t smDir[MAX_PATH * 2];
            _snwprintf(smDir, MAX_PATH * 2, L"%s\\kitewifi", progs);
            SHCreateDirectoryExW(NULL, smDir, NULL);

            wchar_t lnk1[MAX_PATH * 2], lnk2[MAX_PATH * 2];
            _snwprintf(lnk1, MAX_PATH * 2, L"%s\\kitewifi.lnk", smDir);
            _snwprintf(lnk2, MAX_PATH * 2, L"%s\\卸载 kitewifi.lnk", smDir);
            create_shortcut(lnk1, exeDest, NULL, o->installDir, L"kitewifi 热点控制台", exeDest);
            create_shortcut(lnk2, uninstDest, L"--uninstall", o->installDir, L"卸载 kitewifi", uninstDest);
        }
    }

    if (!o->noReg) {
        HKEY k = NULL;
        if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, UNINST_REG_KEY, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL) == ERROR_SUCCESS) {
            wchar_t verW[64] = {0}, uninstCmd[MAX_PATH * 2 + 32], quietCmd[MAX_PATH * 2 + 40];
            MultiByteToWideChar(CP_UTF8, 0, APP_VERSION, -1, verW, 64);
            _snwprintf(uninstCmd, MAX_PATH * 2 + 32, L"\"%s\" --uninstall", uninstDest);
            _snwprintf(quietCmd, MAX_PATH * 2 + 40, L"\"%s\" --uninstall /S", uninstDest);

            reg_set_str(k, L"DisplayName", L"kitewifi");
            reg_set_str(k, L"DisplayVersion", verW);
            reg_set_str(k, L"Publisher", L"kitewifi");
            reg_set_str(k, L"InstallLocation", o->installDir);
            reg_set_str(k, L"DisplayIcon", exeDest);
            reg_set_str(k, L"UninstallString", uninstCmd);
            reg_set_str(k, L"QuietUninstallString", quietCmd);
            reg_set_dword(k, L"EstimatedSize", (DWORD)((exeSize + 1023) / 1024) * 2);
            reg_set_dword(k, L"NoModify", 1);
            reg_set_dword(k, L"NoRepair", 1);
            RegCloseKey(k);
        }
        wchar_t saved[MAX_PATH];
        if (!load_reg_install_dir(saved,MAX_PATH) || _wcsicmp(saved,o->installDir)) {
            lstrcpynW(err,L"无法保存安装位置，请检查管理员权限。",(int)errCch);
            return 6;
        }
    }

    if (o->enableAutostart) {
        wchar_t cmd[MAX_PATH * 2 + 64];
        _snwprintf(cmd, MAX_PATH * 2 + 64, L"\"%s\" --autostart on", exeDest);
        run_hidden_wait(cmd, 15000);
    }

#ifdef KW_SELF_SETUP
    /* The original, unelevated owner launches the installed copy on success. */
    setupResult = o->launchAfter ? 0 : KW_INSTALLED_NO_LAUNCH;
#else
    if (o->launchAfter) {
        ShellExecuteW(NULL, L"open", exeDest, NULL, o->installDir, SW_SHOWNORMAL);
    }
#endif
    return 0;
}

static int perform_uninstall(const setup_opts *o, wchar_t *err, size_t errCch)
{
    (void)err; (void)errCch;
    wchar_t dir[MAX_PATH];
    lstrcpynW(dir, o->installDir, MAX_PATH);
    trim_trailing_slash(dir);

    stop_running_in_dir(dir);

    if (!o->noReg) {
        wchar_t taskCmd[256];
        _snwprintf(taskCmd, 256, L"schtasks.exe /delete /tn \"%s\" /f", KWIFI_TASK);
        run_hidden_wait(taskCmd, 10000);
    }

    wchar_t desk[MAX_PATH] = {0};
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_COMMON_DESKTOPDIRECTORY, NULL, 0, desk)) && desk[0]) {
        wchar_t lnk[MAX_PATH * 2];
        _snwprintf(lnk, MAX_PATH * 2, L"%s\\kitewifi.lnk", desk);
        DeleteFileW(lnk);
    }

    wchar_t progs[MAX_PATH] = {0};
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_COMMON_PROGRAMS, NULL, 0, progs)) && progs[0]) {
        wchar_t smDir[MAX_PATH * 2];
        _snwprintf(smDir, MAX_PATH * 2, L"%s\\kitewifi", progs);
        delete_tree_recursive(smDir);
    }

    if (!o->noReg) {
        RegDeleteTreeW(HKEY_LOCAL_MACHINE, UNINST_REG_KEY);
    }

    wchar_t exeDest[MAX_PATH * 2], uninstDest[MAX_PATH * 2];
    _snwprintf(exeDest, MAX_PATH * 2, L"%s\\kitewifi.exe", dir);
    _snwprintf(uninstDest, MAX_PATH * 2, L"%s\\uninstall.exe", dir);
    DeleteFileW(exeDest);

    if (o->purgeData) {
        wchar_t localApp[MAX_PATH] = {0};
        if (GetEnvironmentVariableW(L"LOCALAPPDATA", localApp, MAX_PATH) > 0 && localApp[0]) {
            wchar_t dataRoot[MAX_PATH * 2];
            _snwprintf(dataRoot, MAX_PATH * 2, L"%s\\Kwifi", localApp);
            delete_tree_recursive(dataRoot);
        }
    }

    wchar_t selfPath[MAX_PATH] = {0};
    GetModuleFileNameW(NULL, selfPath, MAX_PATH);
    if (_wcsicmp(selfPath, uninstDest) == 0) {
        /* running directly from uninstall.exe inside installDir: schedule deferred cleanup */
        wchar_t cmd[MAX_PATH * 4];
        _snwprintf(cmd, MAX_PATH * 4,
                   L"cmd.exe /c ping 127.0.0.1 -n 2 >nul & del /f /q \"%s\" & rmdir \"%s\"",
                   uninstDest, dir);
        STARTUPINFOW si;
        PROCESS_INFORMATION pi;
        ZeroMemory(&si, sizeof(si));
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        ZeroMemory(&pi, sizeof(pi));
        if (CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, L"C:\\", &si, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
    } else {
        DeleteFileW(uninstDest);
        RemoveDirectoryW(dir);
    }
    return 0;
}

/* ---------------- Win32 Installer GUI ---------------- */

static int S(int px, int dpi) { return MulDiv(px, dpi, 96); }

static LRESULT CALLBACK SetupWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
    case WM_CREATE: {
        int dpi = 96;
        HDC hdc = GetDC(hwnd);
        if (hdc) { dpi = GetDeviceCaps(hdc, LOGPIXELSX); ReleaseDC(hwnd, hdc); }

        g_font = CreateFontW(-S(14, dpi), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
        g_fontBold = CreateFontW(-S(18, dpi), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");

        wchar_t verW[64] = {0}, title[128];
        MultiByteToWideChar(CP_UTF8, 0, APP_VERSION, -1, verW, 64);
        _snwprintf(title, 128, L"kitewifi %s 安装向导", verW);

        HWND hTitle = CreateWindowW(L"STATIC", title, WS_CHILD | WS_VISIBLE,
                                    S(24, dpi), S(18, dpi), S(420, dpi), S(28, dpi), hwnd, NULL, g_inst, NULL);
        SendMessageW(hTitle, WM_SETFONT, (WPARAM)g_fontBold, TRUE);

        HWND hSub = CreateWindowW(L"STATIC", L"便携极简热点控制台 · 网卡驱动管理与网络诊断工具",
                                  WS_CHILD | WS_VISIBLE,
                                  S(24, dpi), S(48, dpi), S(420, dpi), S(20, dpi), hwnd, NULL, g_inst, NULL);
        SendMessageW(hSub, WM_SETFONT, (WPARAM)g_font, TRUE);

        HWND hDirLbl = CreateWindowW(L"STATIC", L"安装位置：", WS_CHILD | WS_VISIBLE,
                                     S(24, dpi), S(86, dpi), S(120, dpi), S(20, dpi), hwnd, NULL, g_inst, NULL);
        SendMessageW(hDirLbl, WM_SETFONT, (WPARAM)g_font, TRUE);

        HWND hEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", g_opts.installDir,
                                     WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                     S(24, dpi), S(110, dpi), S(340, dpi), S(28, dpi),
                                     hwnd, (HMENU)IDC_DIR_EDIT, g_inst, NULL);
        SendMessageW(hEdit, WM_SETFONT, (WPARAM)g_font, TRUE);

        HWND hBrowse = CreateWindowW(L"BUTTON", L"浏览...", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                     S(372, dpi), S(109, dpi), S(84, dpi), S(30, dpi),
                                     hwnd, (HMENU)IDC_BROWSE, g_inst, NULL);
        SendMessageW(hBrowse, WM_SETFONT, (WPARAM)g_font, TRUE);

        HWND c1 = CreateWindowW(L"BUTTON", L"创建桌面快捷方式", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                                S(24, dpi), S(156, dpi), S(200, dpi), S(22, dpi),
                                hwnd, (HMENU)IDC_CHK_DESK, g_inst, NULL);
        HWND c2 = CreateWindowW(L"BUTTON", L"创建开始菜单快捷方式与卸载入口", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                                S(24, dpi), S(184, dpi), S(320, dpi), S(22, dpi),
                                hwnd, (HMENU)IDC_CHK_MENU, g_inst, NULL);
        HWND c3 = CreateWindowW(L"BUTTON", L"启用免确认开机自启（计划任务）", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                                S(24, dpi), S(212, dpi), S(320, dpi), S(22, dpi),
                                hwnd, (HMENU)IDC_CHK_AUTO, g_inst, NULL);
        HWND c4 = CreateWindowW(L"BUTTON", L"安装完成后立即启动 kitewifi", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
                                S(24, dpi), S(240, dpi), S(280, dpi), S(22, dpi),
                                hwnd, (HMENU)IDC_CHK_RUN, g_inst, NULL);
        SendMessageW(c1, WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageW(c2, WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageW(c3, WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageW(c4, WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageW(c1, BM_SETCHECK, g_opts.makeDesktop ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(c2, BM_SETCHECK, g_opts.makeStartMenu ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(c3, BM_SETCHECK, g_opts.enableAutostart ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(c4, BM_SETCHECK, g_opts.launchAfter ? BST_CHECKED : BST_UNCHECKED, 0);

        HWND hSt = CreateWindowW(L"STATIC", L"准备就绪", WS_CHILD | WS_VISIBLE,
                                 S(24, dpi), S(278, dpi), S(230, dpi), S(20, dpi),
                                 hwnd, (HMENU)IDC_STATUS, g_inst, NULL);
        SendMessageW(hSt, WM_SETFONT, (WPARAM)g_font, TRUE);

        HWND hOk = CreateWindowW(L"BUTTON", L"立即安装", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                                 S(264, dpi), S(272, dpi), S(96, dpi), S(32, dpi),
                                 hwnd, (HMENU)IDC_INSTALL, g_inst, NULL);
        HWND hCancel = CreateWindowW(L"BUTTON", L"取消", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                     S(368, dpi), S(272, dpi), S(88, dpi), S(32, dpi),
                                     hwnd, (HMENU)IDC_CANCEL, g_inst, NULL);
        SendMessageW(hOk, WM_SETFONT, (WPARAM)g_font, TRUE);
        SendMessageW(hCancel, WM_SETFONT, (WPARAM)g_font, TRUE);
        return 0;
    }
    case WM_CTLCOLORSTATIC: {
        HDC hdc = (HDC)wParam;
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(16, 24, 40));
        return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        if (id == IDC_BROWSE) {
            BROWSEINFOW bi;
            ZeroMemory(&bi, sizeof(bi));
            bi.hwndOwner = hwnd;
            bi.lpszTitle = L"选择 kitewifi 安装目录";
            bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
            PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
            if (pidl) {
                wchar_t chosen[MAX_PATH] = {0};
                if (SHGetPathFromIDListW(pidl, chosen) && chosen[0]) {
                    trim_trailing_slash(chosen);
                    size_t n = wcslen(chosen);
                    if (n < 9 || _wcsicmp(chosen + n - 9, L"\\kitewifi") != 0) {
                        wcscat_s(chosen, MAX_PATH, L"\\kitewifi");
                    }
                    SetDlgItemTextW(hwnd, IDC_DIR_EDIT, chosen);
                }
                CoTaskMemFree(pidl);
            }
            return 0;
        }
        if (id == IDC_INSTALL) {
            GetDlgItemTextW(hwnd, IDC_DIR_EDIT, g_opts.installDir, MAX_PATH);
            trim_trailing_slash(g_opts.installDir);
            g_opts.makeDesktop = (IsDlgButtonChecked(hwnd, IDC_CHK_DESK) == BST_CHECKED);
            g_opts.makeStartMenu = (IsDlgButtonChecked(hwnd, IDC_CHK_MENU) == BST_CHECKED);
            g_opts.enableAutostart = (IsDlgButtonChecked(hwnd, IDC_CHK_AUTO) == BST_CHECKED);
            g_opts.launchAfter = (IsDlgButtonChecked(hwnd, IDC_CHK_RUN) == BST_CHECKED);

            EnableWindow(GetDlgItem(hwnd, IDC_INSTALL), FALSE);
            SetDlgItemTextW(hwnd, IDC_STATUS, L"正在写入文件与快捷方式...");

            wchar_t err[512] = {0};
            int rc = perform_install(&g_opts, err, 512);
            if (rc != 0) {
                EnableWindow(GetDlgItem(hwnd, IDC_INSTALL), TRUE);
                SetDlgItemTextW(hwnd, IDC_STATUS, L"安装失败");
                MessageBoxW(hwnd, err[0] ? err : L"安装失败", L"kitewifi 安装", MB_OK | MB_ICONERROR);
            } else {
                SetDlgItemTextW(hwnd, IDC_STATUS, L"安装完成！");
                MessageBoxW(hwnd, L"kitewifi 已成功安装！", L"kitewifi 安装", MB_OK | MB_ICONINFORMATION);
                DestroyWindow(hwnd);
            }
            return 0;
        }
        if (id == IDC_CANCEL) {
            DestroyWindow(hwnd);
            return 0;
        }
        break;
    }
    case WM_DESTROY:
        if (g_font) DeleteObject(g_font);
        if (g_fontBold) DeleteObject(g_fontBold);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static void parse_cli(void)
{
    ZeroMemory(&g_opts, sizeof(g_opts));
    g_opts.makeDesktop = 1;
    g_opts.makeStartMenu = 1;
    g_opts.launchAfter = 1;

    int argc = 0;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return;

    for (int i = 1; i < argc; i++) {
        const wchar_t *a = argv[i];
        if (_wcsicmp(a, L"/S") == 0 || _wcsicmp(a, L"--silent") == 0) g_opts.silent = 1;
        else if (_wcsicmp(a, L"--uninstall") == 0 || _wcsicmp(a, L"/U") == 0) g_opts.uninstall = 1;
        else if (_wcsicmp(a, L"--purge-data") == 0) g_opts.purgeData = 1;
        else if (_wcsicmp(a, L"--no-desktop") == 0) g_opts.makeDesktop = 0;
        else if (_wcsicmp(a, L"--no-startmenu") == 0) g_opts.makeStartMenu = 0;
        else if (_wcsicmp(a, L"--autostart") == 0) g_opts.enableAutostart = 1;
        else if (_wcsicmp(a, L"--no-launch") == 0) g_opts.launchAfter = 0;
        else if (_wcsicmp(a, L"--no-reg") == 0) g_opts.noReg = 1;
        else if (_wcsnicmp(a, L"/D=", 3) == 0) {
            lstrcpynW(g_opts.installDir, a + 3, MAX_PATH);
            trim_trailing_slash(g_opts.installDir);
        }
    }
    LocalFree(argv);

    if (!g_opts.installDir[0]) {
        if (g_opts.uninstall) {
            wchar_t self[MAX_PATH] = {0};
            GetModuleFileNameW(NULL, self, MAX_PATH);
            wchar_t *slash = wcsrchr(self, L'\\');
            if (slash && _wcsicmp(slash + 1, L"uninstall.exe") == 0) {
                *slash = 0;
                lstrcpynW(g_opts.installDir, self, MAX_PATH);
            } else if (!load_reg_install_dir(g_opts.installDir, MAX_PATH)) {
                default_install_dir(g_opts.installDir, MAX_PATH);
            }
        } else {
            if (!load_reg_install_dir(g_opts.installDir, MAX_PATH)) {
                default_install_dir(g_opts.installDir, MAX_PATH);
            }
        }
    }
}

#ifdef KW_SELF_SETUP
int kw_self_setup(HINSTANCE inst, BOOL uninstall)
#else
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, LPWSTR cmd, int show)
#endif
{
#ifndef KW_SELF_SETUP
    (void)prev; (void)cmd; (void)show;
#endif
    g_inst = inst;
    HRESULT comHr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    parse_cli();
#ifdef KW_SELF_SETUP
    g_opts.uninstall=uninstall;
#endif

    if (g_opts.uninstall) {
        if (!g_opts.silent) {
            wchar_t prompt[MAX_PATH + 128];
            _snwprintf(prompt, MAX_PATH + 128,
                       L"确定从以下目录卸载 kitewifi？\n\n%s\n\n（会同时移除桌面与开始菜单快捷方式）",
                       g_opts.installDir);
            if (MessageBoxW(NULL, prompt, L"卸载 kitewifi", MB_YESNO | MB_ICONQUESTION) != IDYES) {
                if (SUCCEEDED(comHr)) CoUninitialize();
                return 0;
            }
            if (MessageBoxW(NULL, L"是否同时删除本地配置、设备记录与驱动备份 (%LOCALAPPDATA%\\Kwifi)？",
                            L"卸载 kitewifi", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES) {
                g_opts.purgeData = 1;
            }
        }
        wchar_t err[512] = {0};
        int rc = perform_uninstall(&g_opts, err, 512);
        if (!g_opts.silent && rc == 0) {
            MessageBoxW(NULL, L"kitewifi 已卸载完成。", L"卸载 kitewifi", MB_OK | MB_ICONINFORMATION);
        }
        if (SUCCEEDED(comHr)) CoUninitialize();
        return rc;
    }

    if (g_opts.silent) {
        wchar_t err[512] = {0};
        int rc = perform_install(&g_opts, err, 512);
        if (SUCCEEDED(comHr)) CoUninitialize();
        return rc;
    }

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = SetupWndProc;
    wc.hInstance = inst;
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = L"KwifiSetupWnd";
    RegisterClassExW(&wc);

    int dpi = 96;
    HDC hdc = GetDC(NULL);
    if (hdc) { dpi = GetDeviceCaps(hdc, LOGPIXELSX); ReleaseDC(NULL, hdc); }

    int w = S(490, dpi), h = S(360, dpi);
    int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
    int y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;

    g_hwnd = CreateWindowExW(0, wc.lpszClassName, L"kitewifi 安装程序",
                             WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                             x, y, w, h, NULL, NULL, inst, NULL);
    if (!g_hwnd) {
        MessageBoxW(NULL,L"无法创建安装向导，请重新运行程序。",L"kitewifi",MB_ICONERROR);
        if (SUCCEEDED(comHr)) CoUninitialize();
        return 1;
    }
    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(g_hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    if (SUCCEEDED(comHr)) CoUninitialize();
#ifdef KW_SELF_SETUP
    return setupResult;
#else
    return 0;
#endif
}
