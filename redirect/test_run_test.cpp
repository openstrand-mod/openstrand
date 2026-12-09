#include "test_run.h"
#include <cstdio>
#include <string>
#include "../common/test_support.h"
using namespace redirect::test_run;
using redirect::crash::ModuleTable;
using redirect::crash::Text;
int main(){
    bool on=true;
    CHECK(parse(nullptr,on)&&!on);CHECK(parse(L"",on)&&!on);CHECK(parse(L"0",on)&&!on);
    CHECK(parse(L"1",on)&&on);
    CHECK(!parse(L"2",on)&&!on);CHECK(!parse(L"yes",on));CHECK(!parse(L"10",on));CHECK(!parse(L" 1",on));
    // The flags: SILENT is added, the game's own flags (DATA_DISCONTINUITY 1, TIMESTAMP_ERROR 4) stay.
    CHECK(silent_flags(0)==2);CHECK(silent_flags(1)==3);CHECK(silent_flags(4)==6);CHECK(silent_flags(2)==2);
    CHECK((silent_flags(0xFFFFFFFDu)&2)==2);
    // Known exit sites: the landmine's return address and the normal shutdown, nothing else.
    CHECK(site_name(0x19A6CEF)!=nullptr&&std::strstr(site_name(0x19A6CEF),"landmine")!=nullptr);
    CHECK(site_name(0x18EA0BF)!=nullptr&&std::strstr(site_name(0x18EA0BF),"shutdown")!=nullptr);
    CHECK(site_name(0x19A6CE9)==nullptr&&site_name(0)==nullptr);
    CHECK(is_ds(L"ds.exe")&&is_ds(L"DS.EXE")&&!is_ds(L"ds.exe2")&&!is_ds(L"ds.ex")&&!is_ds(L"xds.exe"));
    {   // A stack through ds.exe, kernelbase and an unknown address.
        ModuleTable t;
        t.add(0x7ff600000000ull,0x5000000,L"ds.exe",6);t.add(0x7ffb00000000ull,0x300000,L"KERNELBASE.dll",14);
        const uint64_t frames[]={0x7ffb00001234ull,0x7ff6019a6cefull,0x1111ull};
        Text<1024> out;format_exit(out,"ExitProcess",0,77,t,frames,3);
        const std::wstring s=out.data();
        CHECK(s.find(L"ExitProcess(0 = 0x00000000) on thread 77, stack:")==0);
        CHECK(s.find(L" KERNELBASE.dll+0x1234")!=std::wstring::npos);
        CHECK(s.find(L" ds.exe+0x19a6cef(0x1419a6cef) [landmine:")!=std::wstring::npos);
        CHECK(s.find(L" ?0x1111")!=std::wstring::npos);
        // The landmine text comes only with the exact return address.
        const uint64_t other[]={0x7ff6019a6cf0ull};
        format_exit(out,"TerminateProcess",125,1,t,other,1);
        CHECK(std::wstring(out.data()).find(L"landmine")==std::wstring::npos);
        CHECK(std::wstring(out.data()).find(L"(125 = 0x0000007d)")!=std::wstring::npos);
        // A non-ds module never gets a Ghidra address.
        const uint64_t k[]={0x7ffb00000010ull};format_exit(out,"ExitProcess",3,1,t,k,1);
        CHECK(std::wstring(out.data()).find(L"KERNELBASE.dll+0x10")!=std::wstring::npos&&std::wstring(out.data()).find(L"(0x14")==std::wstring::npos);
        // More frames than the cap are cut; a small buffer truncates, never overflows.
        uint64_t many[40];for(auto& f:many)f=0x7ffb00000010ull;
        Text<4096> big;format_exit(big,"ExitProcess",0,1,t,many,40);
        size_t seen=0;for(size_t at=0;(at=std::wstring(big.data()).find(L"KERNELBASE",at))!=std::wstring::npos;++at)++seen;
        CHECK(seen==kMaxFrames);
        Text<64> tiny;format_exit(tiny,"ExitProcess",0,1,t,many,40);CHECK(tiny.overflow()&&tiny.size()==63);
    }
    if(!failures)std::puts("test run (audio mute, exit trace) checks passed");
    return failures?1:0;
}
