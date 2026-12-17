// Unicode folders: a player whose Windows user name or game library is not ASCII (C:\Users\José, D:\Spiele\Ä, a
// Greek, Cyrillic or Japanese name, an emoji, spaces). The narrow encoding everywhere is UTF-8 (../common/utf8.h);
// canonical() keeps any such name and folds its case the way Windows compares names (path_map.cpp fold).
//
// Host (Linux) and Windows: the codec, canonical()/within()/map()/map_query() with such names, the start ticket's text
// round trip (startup_policy.h). Windows only (also under WSL interop): the system's case table against
// CompareStringOrdinal for every UTF-16 unit, the codec against MultiByteToWideChar/WideCharToMultiByte, NTFS opening
// a name in another case and refusing another normalisation, and a real start ticket read by release_redirect_enabled()
// in a child copy of this exe started from a folder named in four scripts.
//   unicode-test[.exe]                  all of the above; exit 0 when every check holds
//   unicode-test.exe --interop-check    exits 0 (lets a WSL Makefile tell "cannot run .exe" from a failure)
#include <cstring>
#ifdef _WIN32
#include <windows.h>
#include "release_startup_win.h"
#endif
#include "startup_policy.h"
#include "../common/utf8.h"
#include <algorithm>
#include <cstdio>
#include <ctime>
#include <iostream>
#include <vector>
#include "../common/test_support.h"
namespace {
template<class F> bool throws(F f) {try{f();}catch(const std::exception&){return true;}return false;}
const std::string JoseUtf8="C:\\Users\\Jos\xc3\xa9 M\xc3\xbcller";   // C:\Users\José Müller (precomposed é, ü)
const std::wstring Jose=L"C:\\Users\\Jos\u00e9 M\u00fcller";
const std::wstring JoseUpper=L"C:\\USERS\\JOS\u00c9 M\u00dcLLER";

void codec() {
    std::wstring w;
    check_msg(unicode::decode(JoseUtf8,w)&&w==Jose&&unicode::narrow(w)==JoseUtf8,"UTF-8 round trip of an accented path");
    const std::string mixed="D:\\\xce\x91\xce\xb8\xce\xae\xce\xbd\xce\xb1\\\xd0\x9c\xd0\xb0\xd1\x80\xd0\xb8\xd1\x8f\\\xe6\x9d\x8e \xf0\x9f\x98\x80";
    check_msg(unicode::decode(mixed,w)&&w==L"D:\\\u0391\u03b8\u03ae\u03bd\u03b1\\\u041c\u0430\u0440\u0438\u044f\\\u674e \U0001F600"&&unicode::narrow(w)==mixed,
          "UTF-8 round trip of Greek, Cyrillic, CJK and an emoji (four bytes; a surrogate pair on Windows)");
    for(const char* broken:{"\xc3","\x80","\xff","\xc0\xaf","\xe0\x80\xaf","\xed\xa0\x80","\xf4\x90\x80\x80","\xf8\x88\x80\x80\x80","a\xe6\x9d"})
        check_msg(!unicode::decode(broken,w),"cut, overlong, surrogate and out-of-range UTF-8 is refused");
    check_msg(throws([]{unicode::wide("\xc3(");})&&throws([]{unicode::narrow(std::wstring(1,wchar_t(0xD800)));})&&throws([]{unicode::narrow(std::wstring(1,wchar_t(0xDC00))+L"x");}),
          "unpaired surrogates have no UTF-8 spelling");
}

void paths() {
    using namespace redirect;
    check_msg(canonical(Jose)==L"c:\\users\\jos\u00e9 m\u00fcller","a precomposed name is kept, ASCII lowered");
    check_msg(canonical(JoseUpper)==canonical(Jose),"\u00c9/\u00e9 and \u00dc/\u00fc are one name");
    check_msg(canonical(L"C:\\\u0391\u0398\u0397\u039d\u0391")==canonical(L"c:\\\u03b1\u03b8\u03b7\u03bd\u03b1")&&!canonical(L"C:\\\u0391\u0398\u0397\u039d\u0391").empty(),"Greek letters fold");
    check_msg(canonical(L"C:\\\u041c\u0410\u0420\u0418\u042f")==canonical(L"c:\\\u043c\u0430\u0440\u0438\u044f")&&!canonical(L"c:\\\u043c\u0430\u0440\u0438\u044f").empty(),"Cyrillic letters fold");
    check_msg(canonical(L"C:\\\u0141UKASZ")==L"c:\\\u0142ukasz","Latin Extended-A folds (\u0141 to \u0142)");
    check_msg(canonical(L"D:\\\u30b2\u30fc\u30e0\\\u674e \U0001F600")==L"d:\\\u30b2\u30fc\u30e0\\\u674e \U0001F600","CJK and an emoji pass unchanged");
    check_msg(canonical(L"C:\\Users\\Jose\u0301 M\u00fcller")!=canonical(Jose),"no normalisation: e + U+0301 is another name, as on NTFS");
    for(auto& s:{std::wstring(L"c:\\a\u0085b"),std::wstring(L"c:\\a\u009fb"),std::wstring(L"c:\\a\x7f"),std::wstring(L"c:\\a")+wchar_t(0xD800)+L"b",
                 std::wstring(L"c:\\a")+wchar_t(0xDC00),std::wstring(L"c:\\a")+wchar_t(0xDBFF)})
        check_msg(canonical(s).empty(),"C1 controls, DEL and unpaired surrogates are refused");
    for(auto s:{L"c:\\x\\COM\u00b9",L"c:\\x\\lpt\u00b2.txt",L"c:\\x\\Com\u00b3.log"}) check_msg(canonical(s).empty(),"COM/LPT with a superscript digit are device names");
    check_msg(!canonical(L"c:\\x\\com\u00b4").empty()&&!canonical(L"c:\\x\\comet\u00b9").empty(),"other names with those letters are not");
    check_msg(fold(L'A')==L'a'&&fold(0x00c9)==0x00e9&&fold(0x00e9)==0x00e9&&fold(0x4e2d)==0x4e2d,"fold of one unit");
    check_msg(within(canonical(JoseUpper+L"\\AppData\\Local\\x"),canonical(Jose+L"\\AppData\\Local"))&&!within(canonical(L"C:\\Users\\Jos\u00e9 M\u00fcllerin\\x"),canonical(Jose)),
          "within() across case, not across a longer name");
    // The release layout of a player named José with the game on D:\Spiele\Ä: the data folder in his LocalAppData.
    const std::wstring local=Jose+L"\\AppData\\Local",data=local+L"\\OpenStrand\\redirect-data";
    Policy u{data,L"D:\\Spiele\\\u00c4\\Steam",{{local,data+L"\\local"}}};u.allowNestedInstance=true;
    auto save=map(u,JoseUpper+L"\\APPDATA\\Local\\KojimaProductions\\DeathStrandingDC\\x",true);
    check_msg(save.action==Action::redirect&&save.path==canonical(data)+L"\\local\\kojimaproductions\\deathstrandingdc\\x","his save, written in another case, lands in the data folder");
    check_msg(map(u,data+L"\\local\\x",true).action==Action::allow,"the data folder itself is not mapped again");
    check_msg(map(u,L"D:\\SPIELE\\\u00e4\\Steam\\steamapps\\x",true).action==Action::deny,"no write into the Steam folder, in any case");
    check_msg(map(u,local+L"\\Other\\x",false).action==Action::redirect,"reads under his LocalAppData use the copy");
    auto files=map_query(u,JoseUpper+L"\\AppData\\Local\\KojimaProductions\\*",true);
    check_msg(files.action==Action::redirect&&files.path==canonical(data)+L"\\local\\kojimaproductions\\*","enumeration under his folder lists the copy");
    check_msg(map_query(u,local+L"\\KojimaProductions\\Spielst\u00e4nde*",true).action==Action::redirect,"a wildcard leaf with a non-ASCII letter");
    check_msg(map_query(u,JoseUpper+L"\\AppData\\Local\\.\\KojimaProductions").action==Action::deny,"an unclean path in another case is still refused, never passed through");
    check_msg(map_query(u,L"C:\\Users\\Jos\u00e9 M\u00fcllerin\\x").action==Action::allow,"a longer user name is another folder");
}

// The start ticket of a player named José: values written as UTF-8, read back, bound to his game.
release_startup::Values ticketValues(const std::wstring& base,const std::wstring& exe,uint64_t now) {
    auto n=[](const std::wstring& w){return unicode::narrow(w);};
    std::wstring local=base+L"\\AppData \u0141\u00f3d\u017a\\Local",data=local+L"\\OpenStrand";
    return {{"COOP_MODULE_INSTANCE",n(data)},{"COOP_REDIRECT_INSTANCE",n(data+L"\\redirect-data")},{"COOP_REDIRECT_STEAM",n(base+L"\\Steam \u00c4")},
            {"COOP_REAL_LOCAL",n(local)},{"COOP_REAL_ROAMING",n(base+L"\\AppData \u0141\u00f3d\u017a\\Roaming")},
            {"COOP_REAL_DOCUMENTS",n(base+L"\\\u0414\u043e\u043a\u0443\u043c\u0435\u043d\u0442\u044b")},{"COOP_REAL_SAVEDGAMES",n(base+L"\\\u4fdd\u5b58")},
            {"COOP_MODULE_POLICY","allowlist"},{"COOP_NETWORK_POLICY","enforce"},{"COOP_NETWORK_PEERS","127.0.0.1"},
            {"target",n(exe)},{"expires",std::to_string(now+120)}};
}
std::string ticketText(const release_startup::Values& v) {std::string out;for(auto& e:v)out+=e.first+"="+e.second+"\n";return out;}

void ticket() {
    const std::wstring base=L"C:\\Users\\Jos\u00e9 M\u00fcller\\\u0391\u03b8\u03ae\u03bd\u03b1 \u674e",exe=L"D:\\Spiele\\\u00c4\\DEATH STRANDING DIRECTORS CUT\\ds.exe";
    auto v=ticketValues(base,exe,1000);
    release_startup::Values parsed;
    check_msg(!throws([&]{parsed=release_startup::parse(ticketText(v));})&&parsed==v,"a UTF-8 ticket parses back to the same values");
    check_msg(release_startup::valid(parsed,exe,1000)&&release_startup::valid(parsed,L"d:\\SPIELE\\\u00e4\\death stranding directors cut\\DS.EXE",1000),"it is valid for his game, in any case");
    check_msg(!release_startup::valid(parsed,L"D:\\Spiele\\A\\DEATH STRANDING DIRECTORS CUT\\ds.exe",1000),"and for no other folder");
    check_msg(release_startup::wide(v.at("COOP_REAL_SAVEDGAMES"))==base+L"\\\u4fdd\u5b58","the environment value is the wide text the launcher had");
    check_msg(throws([]{release_startup::parse("target=C:\\Jos\xe9\\ds.exe\n");}),"bytes that are not UTF-8 are refused (an ANSI \u00e9)");
    check_msg(throws([]{release_startup::parse("target=C:\\a\x01""b\n");})&&throws([]{release_startup::parse("target=C:\\a\x7f\n");}),"control characters are refused");
}

#ifdef _WIN32
std::wstring envValue(const wchar_t* key) {wchar_t b[32768];SetLastError(0);auto n=GetEnvironmentVariableW(key,b,32768);return n&&n<32768?std::wstring(b,n):L"<unset>";}
std::wstring selfPath() {wchar_t b[32768];auto n=GetModuleFileNameW(nullptr,b,32768);return n&&n<32768?std::wstring(b,n):L"";}

void systemCase() {
    // Every unit outside ASCII: fold keeps the name (the system calls it the same) and never yields ASCII, and two units
    // fold alike exactly when CompareStringOrdinal(..., TRUE), the comparison of file names, calls them equal.
    std::vector<wchar_t> units;bool kept=true;
    for(unsigned c=0x80;c<0x10000;++c) {
        if(c>=0xD800&&c<=0xDFFF)continue;
        wchar_t u=wchar_t(c),f=redirect::fold(u);units.push_back(u);
        if(!f||f<0x80||CompareStringOrdinal(&u,1,&f,1,TRUE)!=CSTR_EQUAL){if(kept)std::fprintf(stderr,"unit %04x folds to %04x\n",c,unsigned(f));kept=false;}
    }
    check_msg(kept,"fold keeps every unit's name and never makes it ASCII");
    std::sort(units.begin(),units.end(),[](wchar_t a,wchar_t b){return CompareStringOrdinal(&a,1,&b,1,TRUE)==CSTR_LESS_THAN;});
    bool same=true;
    for(size_t i=1;i<units.size();++i) {
        bool equal=CompareStringOrdinal(&units[i-1],1,&units[i],1,TRUE)==CSTR_EQUAL;
        if(equal!=(redirect::fold(units[i-1])==redirect::fold(units[i]))){if(same)std::fprintf(stderr,"units %04x %04x\n",unsigned(units[i-1]),unsigned(units[i]));same=false;}
    }
    check_msg(same,"fold classes are CompareStringOrdinal's ignore-case classes");
}

void systemCodec() {
    // Every code point (all scalar values, in one text) and the broken sequences: the same answer as Windows' own UTF-8.
    std::wstring all;for(char32_t cp=1;cp<=0x10FFFF;++cp)if(cp<0xD800||cp>0xDFFF)unicode::append(all,cp);
    std::string ours;check_msg(unicode::encode(all,ours),"encode every scalar value");
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,all.data(),int(all.size()),nullptr,0,nullptr,nullptr);
    std::string theirs(size_t(n>0?n:0),'\0');WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,all.data(),int(all.size()),theirs.data(),n,nullptr,nullptr);
    check_msg(n>0&&ours==theirs,"encode equals WideCharToMultiByte(CP_UTF8)");
    std::wstring back;check_msg(unicode::decode(theirs,back)&&back==all,"decode of Windows' UTF-8 gives every scalar value back");
    for(const std::string broken:{"\xc3","\x80","\xff","\xc0\xaf","\xe0\x80\xaf","\xed\xa0\x80","\xed\xbf\xbf","\xf4\x90\x80\x80","a\xe6\x9d"}) {
        std::wstring w;bool mine=unicode::decode(broken,w);
        bool windows=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,broken.data(),int(broken.size()),nullptr,0)!=0;
        check_msg(!mine&&!windows,"broken UTF-8 is refused by both");
    }
    for(auto lone:{std::wstring(1,wchar_t(0xD800)),std::wstring(1,wchar_t(0xDFFF))+L"a"}) {
        std::string s;bool windows=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,lone.data(),int(lone.size()),nullptr,0,nullptr,nullptr)!=0;
        check_msg(!unicode::encode(lone,s)&&!windows,"an unpaired surrogate is refused by both");
    }
}

// A folder named in four scripts with spaces and an emoji, under the Windows temp folder (long form: canonical() refuses
// 8.3 names). Files there: another case opens the same file, another normalisation does not.
std::wstring stage() {
    wchar_t temp[32768],full[32768];auto n=GetTempPathW(32768,temp);
    if(!n||n>=32768||!GetLongPathNameW(temp,full,32768))return L"";
    std::wstring base=std::wstring(full)+L"openstrand-unicode-"+std::to_wstring(GetCurrentProcessId())+L"-Jos\u00e9 \u03a9\u03bc\u03ad\u03b3\u03b1 \u041c\u0438\u0440 \u4e2d\u6587 \U0001F600";
    std::error_code ec;std::filesystem::remove_all(base,ec);
    return std::filesystem::create_directories(base,ec)?base:L"";
}
void systemFiles(const std::wstring& base) {
    auto file=unicode::path(unicode::narrow(base)+"\\Jos\xc3\xa9.txt");   // the mod's reading of a UTF-8 config path
    HANDLE h=CreateFileW(file.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    check_msg(h!=INVALID_HANDLE_VALUE,"create a file named from UTF-8");if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);
    auto upper=base+L"\\JOS\u00c9.TXT";
    h=CreateFileW(upper.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    check_msg(h!=INVALID_HANDLE_VALUE,"NTFS opens it in another case, as canonical() assumes");
    if(h!=INVALID_HANDLE_VALUE) {
        wchar_t final[32768];auto n=GetFinalPathNameByHandleW(h,final,32768,FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);CloseHandle(h);
        std::wstring f(final,n<32768?n:0);if(f.compare(0,4,L"\\\\?\\")==0)f.erase(0,4);
        check_msg(!f.empty()&&redirect::canonical(f)==redirect::canonical(upper)&&!redirect::canonical(f).empty(),"its final path and the asked path are one canonical path (module evidence)");
    }
    auto decomposed=base+L"\\Jose\u0301.txt";
    check_msg(GetFileAttributesW(decomposed.c_str())==INVALID_FILE_ATTRIBUTES,"NTFS keeps e + U+0301 apart, as canonical() does");
    SetEnvironmentVariableW(L"OPENSTRAND_UNICODE_TEST",base.c_str());
    check_msg(envValue(L"OPENSTRAND_UNICODE_TEST")==base,"the environment holds the folder exactly");
    SetEnvironmentVariableW(L"OPENSTRAND_UNICODE_TEST",nullptr);
}

// The release start: this exe, copied into the Unicode folder, starts as the "game" with a ticket in a LocalAppData of
// that folder; release_redirect_enabled() must take the ticket and set every value as the wide text written.
int ticketChild() {
    auto exe=selfPath();auto base=exe.substr(0,exe.find_last_of(L'\\'));
    auto expected=ticketValues(base,exe,0);
    auto file=unicode::wide(expected.at("COOP_REAL_LOCAL"))+L"\\OpenStrand\\launcher-session.ini";
    bool on=release_redirect_enabled()&&release_ticket_selected;
    check_msg(on,"release_redirect_enabled() takes the ticket from the Unicode LocalAppData");
    for(auto key:release_startup::Keys) check_msg(envValue(unicode::wide(key).c_str())==unicode::wide(expected.at(key)),"each ticket value reaches the environment exactly");
    check_msg(GetFileAttributesW(file.c_str())==INVALID_FILE_ATTRIBUTES,"the ticket is used once (deleted)");
    std::fprintf(stderr,"ticket child: failures=%d\n",failures);
    return failures?3:0;
}
void systemTicket(const std::wstring& base) {
    auto exe=base+L"\\unicode-test.exe";
    if(!CopyFileW(selfPath().c_str(),exe.c_str(),FALSE)){check_msg(false,"copy the test into the Unicode folder");return;}
    auto v=ticketValues(base,exe,uint64_t(std::time(nullptr)));
    auto local=unicode::wide(v.at("COOP_REAL_LOCAL"));
    std::error_code ec;std::filesystem::create_directories(std::filesystem::path(local)/L"OpenStrand",ec);
    auto text=ticketText(v);auto file=local+L"\\OpenStrand\\launcher-session.ini";
    HANDLE h=CreateFileW(file.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);DWORD put=0;
    bool written=h!=INVALID_HANDLE_VALUE&&WriteFile(h,text.data(),DWORD(text.size()),&put,nullptr)&&put==text.size();
    if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);
    check_msg(written,"write the ticket");if(!written)return;
    for(auto key:release_startup::Keys)SetEnvironmentVariableW(unicode::wide(key).c_str(),nullptr);   // no explicit lab environment
    SetEnvironmentVariableW(L"COOP_THREAD_TRACE",nullptr);
    SetEnvironmentVariableW(L"LOCALAPPDATA",local.c_str());
    std::wstring command=L"\""+exe+L"\" --ticket-child";STARTUPINFOW si{};si.cb=sizeof si;PROCESS_INFORMATION pi{};
    if(!CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,base.c_str(),&si,&pi)){check_msg(false,"start the ticket child");return;}
    WaitForSingleObject(pi.hProcess,60000);DWORD code=1;GetExitCodeProcess(pi.hProcess,&code);CloseHandle(pi.hProcess);CloseHandle(pi.hThread);
    check_msg(code==0,"the ticket child takes a UTF-8 ticket in a Unicode folder");
}
#endif
}

int main(int argc,char** argv) {
    if(argc==2&&!std::strcmp(argv[1],"--interop-check"))return 0;
#ifdef _WIN32
    if(argc==2&&!std::strcmp(argv[1],"--ticket-child"))return ticketChild();
#endif
    codec();paths();ticket();
    {   // A packaged game: the Steam, Epic and Xbox app builds take a ticket; any other build plays as the plain game.
        CHECK(!release_startup::unsupported_package(true,0x698aa5db,0x86e0000));   // the Xbox app's build: mapped
        CHECK(release_startup::unsupported_package(true,0x698aa5db,0x86f0000));    // another package version
        CHECK(!release_startup::unsupported_package(true,mod::stamps::Steam.stamp,mod::stamps::Steam.imageSize));
        CHECK(!release_startup::unsupported_package(true,mod::stamps::Epic.stamp,mod::stamps::Epic.imageSize));
        CHECK(release_startup::unsupported_package(true,mod::stamps::Steam.stamp,mod::stamps::Epic.imageSize));
        CHECK(!release_startup::unsupported_package(false,0x698aa5db,0x86e0000));   // not packaged: decided as before
    }
#ifdef _WIN32
    systemCase();systemCodec();
    auto base=stage();check_msg(!base.empty(),"make the Unicode test folder");
    if(!base.empty()) {
        systemFiles(base);systemTicket(base);
        if(!failures){std::error_code ec;std::filesystem::remove_all(base,ec);}   // a failing run keeps it for inspection
    }
#endif
    std::cout<<"unicode-test: failures="<<failures<<"\n";
    return failures?1:0;
}
