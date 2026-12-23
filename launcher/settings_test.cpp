// Game-free check of what main.cpp used to hold: the launcher.ini save (settings.h), the diagnostics header and the
// exporter's command line (diagnose.h), and the log line for a failure the launcher carries on after (swallow.h).
#include "settings.h"
#include "diagnose.h"
#include "swallow.h"
#include "strand.h"
#include <filesystem>
#include <set>
#include <string>
#include <vector>
#include <unistd.h>
#define TEST_LABEL "launcher settings"
#include "../common/test_support.h"
namespace fs=std::filesystem;
namespace st=launcher::settings;
namespace dg=launcher::diagnose;
using testsup::read_file;using testsup::write_file;

static std::string get(const std::string& ini,const std::string& key){return launcher::strand::iniGet(ini,"launcher",key);}

int main(){
    testsup::TempDir dir("settings");
    auto file=dir.path/"launcher.ini";
    st::Values v;v.choice=1;v.port=49123;v.groupSecret=77;v.playerNumber=424242;v.groupPolicy="public";v.challenge="DSR1-x";v.quickChat=false;v.styleForAll=false;v.showAll=true;v.crashSeenMs=1796825040123LL;

    // ---- the pairs: every key once, every value as it is read back
    {   auto p=st::pairs(v,"Sam","D:\\Games\\DS");std::set<std::string> keys;
        for(auto& kv:p)keys.insert(kv.first);
        CHECK(keys.size()==p.size()&&p.size()==18);
        CHECK(p.front().first=="name"&&p.back().first=="crash_seen_ms");
    }
    // ---- a save keeps the other sections and writes the values
    {   write_file(file,"[launcher]\nname=Old\n\n[server-abc]\nshare=yes\n");
        auto r=st::save(file,v,"Sam","D:\\Games\\DS",{{"voice","on"}});
        CHECK(r.ok&&r.note.empty());
        auto ini=read_file(file);
        CHECK(get(ini,"name")=="Sam"&&get(ini,"game")=="D:\\Games\\DS"&&get(ini,"port")=="49123"&&get(ini,"group_secret")=="77");
        CHECK(get(ini,"player_id")=="424242"&&get(ini,"group_policy")=="public"&&get(ini,"quick_chat")=="0"&&get(ini,"show_all_settings")=="1"&&get(ini,"show_advanced").empty()&&get(ini,"voice")=="on");
        CHECK(get(ini,"crash_seen_ms")=="1796825040123");   // the acknowledged crash survives a restart
        CHECK(ini.find("[server-abc]")!=std::string::npos&&ini.find("share=yes")!=std::string::npos);   // the per-server section survives
    }
    // ---- a name with a line break writes nothing and says why
    {   auto before=read_file(file);
        auto r=st::save(file,v,"Sam\nport=1","D:\\Games\\DS",{});
        CHECK(!r.ok&&r.note=="settings not saved: the name or the game folder holds a line break"&&read_file(file)==before);
        r=st::save(file,v,"Sam","D:\\Games\r\nDS",{});
        CHECK(!r.ok&&read_file(file)==before);
    }
    // ---- a file that exists but cannot be read is not rewritten from nothing
    {   auto unreadable=dir.path/"folder.ini";fs::create_directories(unreadable);   // a folder where the file should be
        auto r=st::save(unreadable,v,"Sam","D:\\Games\\DS",{});
        CHECK(!r.ok&&r.note.find("settings not saved")!=std::string::npos&&fs::is_directory(unreadable));
        // a file the program cannot open (held by another program): nothing is written back from an empty text
        auto held=dir.path/"held.ini";write_file(held,"[launcher]\nname=Kept\n[server-x]\nshare=yes\n");
        std::error_code ec;fs::permissions(held,fs::perms::none,ec);
        if(!ec&&geteuid()!=0){
            auto r2=st::save(held,v,"Sam","D:\\Games\\DS",{});
            fs::permissions(held,fs::perms::owner_all,ec);
            CHECK(!r2.ok&&r2.note.find("cannot be read")!=std::string::npos&&read_file(held).find("share=yes")!=std::string::npos&&get(read_file(held),"name")=="Kept");
        }
        CHECK(st::read(unreadable).empty()&&st::read(dir.path/"none.ini").empty());   // a reader falls back to its defaults
    }
    // ---- the exporter's command line
    {   CHECK(dg::quoteArgument(L"C:\\a b\\c")==L"\"C:\\a b\\c\"");
        CHECK(dg::quoteArgument(L"x\"y")==L"\"x\\\"y\"");                     // a quote is escaped
        CHECK(dg::quoteArgument(L"dir\\")==L"\"dir\\\\\"");                   // a trailing backslash is doubled before the closing quote
        CHECK(dg::quoteArgument(L"a\\\"b")==L"\"a\\\\\\\"b\"");               // backslashes before a quote are doubled, then the quote
        dg::Command c{L"C:\\ps.exe",L"C:\\run\\diag.ps1",L"1.2.3",L"D:\\data",L"D:\\data\\r.txt",L"C:\\run\\result.txt",L""};
        auto cmd=dg::exporterCommand(c);
        CHECK(cmd.find(L" -File \"C:\\run\\diag.ps1\" -Version \"1.2.3\" -DataDir \"D:\\data\"")!=std::wstring::npos&&cmd.find(L"-NoOpen")!=std::wstring::npos);
        CHECK(cmd.find(L"-GameDir")==std::wstring::npos);
        c.gameDir=L"E:\\Steam\\DS";
        CHECK(dg::exporterCommand(c).find(L" -GameDir \"E:\\Steam\\DS\"")!=std::wstring::npos);
    }
    // ---- the header
    {   dg::Facts f;f.version="9.9";f.savedAt=1234;
        auto h=dg::header(f);
        CHECK(h.find("launcher: OpenStrand 9.9\n")==0&&h.find("game folder: (not set)")!=std::string::npos&&h.find("ds.exe: missing")!=std::string::npos);
        CHECK(h.find("avrt.dll in the game folder: missing")!=std::string::npos&&h.find("game running: unknown")!=std::string::npos&&h.find("saved (UTC seconds): 1234\n")!=std::string::npos);
        f.gameFolder="D:\\DS";f.avrt=true;f.modDll=true;f.build="supported build";f.running="no";
        h=dg::header(f);
        CHECK(h.find("game folder: D:\\DS")!=std::string::npos&&h.find("avrt.dll in the game folder: present")!=std::string::npos&&h.find("mod.dll: present")!=std::string::npos&&h.find("game running: no")!=std::string::npos);
    }
    // ---- a swallowed failure leaves one line, and a repeat does not fill the log
    {   std::vector<std::string> lines;
        launcher::swallowed().sink([&](const std::string& l){lines.push_back(l);});
        launcher::logSwallow("saving the index",std::runtime_error("disk full"));
        CHECK(lines.size()==1&&lines[0]=="saving the index failed (carried on): disk full");
        launcher::logSwallow("saving the index",std::runtime_error("disk full"));
        CHECK(lines.size()==1);                                                // the same failure at the same place
        launcher::logSwallow("saving the index",std::runtime_error("access denied"));
        launcher::logSwallow("reading the history",std::runtime_error("access denied"));
        CHECK(lines.size()==3);                                                // other words, and another place
        launcher::swallowed().clear("saving the index");
        launcher::logSwallow("saving the index",std::runtime_error("access denied"));
        CHECK(lines.size()==4);                                                // it worked in between
        try{throw 5;}catch(...){launcher::logSwallowCurrent("a catch-all");}
        CHECK(lines.size()==5&&lines.back().find("unknown error")!=std::string::npos);
        try{throw std::runtime_error("boom");}catch(...){launcher::logSwallowCurrent("a catch-all 2");}
        CHECK(lines.back()=="a catch-all 2 failed (carried on): boom");
        launcher::swallowed().sink(nullptr);
        launcher::logSwallow("nobody listens",std::string("fine"));            // no sink: nothing happens
        CHECK(lines.size()==6);
    }
    return failures?1:0;
}
