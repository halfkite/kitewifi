#include "../native/updates.cpp"
#include <cassert>
#include <io.h>
using namespace updates;

int main(int argc,char **argv) {
    assert(parseVersion("1.10.0")>parseVersion("1.9.99"));
    assert(parseVersion("1.5.1")>parseVersion("1.5.1-r1"));
    assert(parseVersion("1.5.0")<parseVersion(APP_VERSION));
    assert(parseVersion("1.0.0/../bad")[0]<0);
    assert(validMirror("https://example.org/path/"));
    assert(!validMirror("https://user@example.org/"));
    assert(!validMirror("http://example.org/"));
    const string hash="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    Hash sha;
    assert(sha.append((BYTE*)"abc",3));
    assert(sha.finish()==hash);
    const string asset="kitewifi-1.10.0.exe";
    const string ok=R"({"tag_name":"v1.10.0","body":"test","prerelease":false,"draft":false,"assets":[{"state":"uploaded","name":")"+asset+
      R"(","size":3,"browser_download_url":")"+base+"v1.10.0/"+asset+R"(","digest":"sha256:)"+hash+R"("}]})";
    auto r=parseRelease(ok);
    assert(r.version=="1.10.0" && r.files[0].size==3 && !r.files[1].size);
    for(const string& key:{"false","sha256:","https://github.com","uploaded"}){
        auto invalid=ok;
        invalid.replace(invalid.find(key),key.size(),"bad");
        assert(parseRelease(invalid).version.empty());
    }
    state.release=r;
    assert(dispatch(L".",R"({"action":"install","version":"1.10.0"})").find("error")!=string::npos);
    FILE* tmp=_wfopen(L"setup-check.tmp",L"w+bD");
    assert(tmp);
    assert(fwrite("abc",1,3,tmp)==3);
    rewind(tmp);
    auto handle=(HANDLE)_get_osfhandle(_fileno(tmp));
    assert(verifiedSetup(handle,r.files[0]));
    rewind(tmp);
    assert(fwrite("xyz",1,3,tmp)==3);
    rewind(tmp);
    assert(!verifiedSetup(handle,r.files[0]));
    fclose(tmp);
    assert(dispatch(L".",R"({"action":"download","version":"1.10.0","kind":1,"source":0})").find("error")!=string::npos);
    state.release.version="1.4.0";
    assert(dispatch(L".",R"({"action":"download","version":"1.4.0","kind":0,"source":0})").find("error")!=string::npos);
    puts("PASS: versions, HTTPS, asset matching, digest, downgrade prevention");
    if(argc<2 || strcmp(argv[1],"--live"))return 0;
    string data;
    auto err=receive(api,&data,nullptr,{});
    if(!err.empty()){puts(err.c_str());return 2;}
    auto live=parseRelease(data);
    printf("GitHub %s: portable=%zu installer=%zu\n",live.version.c_str(),live.files[0].size,live.files[1].size);
    assert(!live.version.empty() && live.files[0].size && live.files[1].size);
    cache(L".",data);
    assert(data==cache(L"."));
    const auto &pkg=live.files[0];
    int passed=0;
    for(auto prefix:mirrors){
        FILE* tmp=_wfopen(L"update-check.tmp",L"w+bD");
        assert(tmp);
        err=receive(prefix+base+"v"+live.version+"/"+pkg.name,nullptr,tmp,pkg);
        fclose(tmp);
        printf("%s: %s\n",prefix.empty()?"GitHub":prefix.c_str(),err.empty()?"size + SHA-256 OK":err.c_str());
        if(err.empty())passed++;
    }
    return passed?0:3;
}
