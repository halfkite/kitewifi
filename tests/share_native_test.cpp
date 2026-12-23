// Verify the embedded executable and pipe protocol using an empty loopback-only fixture.
#include "../native/share.cpp"
#include <cassert>
int main(){
    vector<BYTE> damaged(share_start,share_end),raw;
    assert(!unpack(damaged.data(),32,raw));
    damaged[0]^=1;
    assert(!unpack(damaged.data(),damaged.size(),raw));
    wstring sandbox=L"share-state-"+to_wstring(GetCurrentProcessId());
    assert(CreateDirectoryW(sandbox.c_str(),nullptr));
    auto root=sandbox.c_str();
    auto result=request(root,R"({"action":"status"})");
    assert(result.find("\"addresses\"")!=string::npos);
    assert(result.find("\"drives\"")!=string::npos);
    assert(result.find("\"status\"")==string::npos);
    // A path in JSON cannot replace the user's native folder selection.
    assert(request(root,R"({"action":"start","folder":"C:\\","address":"192.168.1.1/24"})").find("error")!=string::npos);
    char cwd[MAX_PATH];
    DWORD size=GetCurrentDirectoryA(MAX_PATH,cwd);
    assert(size>0&&size<MAX_PATH);
    folder=string(cwd)+"\\share-session-"+to_string(GetCurrentProcessId());
    assert(CreateDirectoryA(folder.c_str(),nullptr));
    result=request(root,R"({"action":"start","address":"127.0.0.1/32","password":"A2B3C4D5","generated":1,"includePassword":1,"durationSeconds":1})");
    assert(result.find("\"TemporaryPassword\":\"A2B3C4D5\"")!=string::npos);
    assert(result.find("\"IncludePassword\":true")!=string::npos);
    Sleep(1250);
    result=request(root,R"({"action":"status"})");
    assert(result.find("\"drives\"")!=string::npos&&result.find("\"status\"")==string::npos);
    auto selected=folder;
    reset();
    folder.clear();
    result=request(root,R"({"action":"status"})");
    assert(folder==selected);
    assert(result.find("\"IncludePassword\":true")!=string::npos);
    assert(result.find("A2B3C4D5")==string::npos&&result.find("\"status\"")==string::npos);
    assert(RemoveDirectoryA(folder.c_str()));
    assert(request(root,R"({"action":"stop"})").find("stopped")!=string::npos);
    assert(!child);
    assert(MoveFileExW((sandbox+L"\\kwshare.exe").c_str(),L"kwshare.exe",MOVEFILE_REPLACE_EXISTING));
    assert(DeleteFileW((sandbox+L"\\share-settings.json").c_str()));
    assert(RemoveDirectoryW(root));
    puts("PASS: embedded helper, picker, expiry, restored settings and folder without credentials");
}
