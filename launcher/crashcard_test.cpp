// Game-free check of the crash card's decision (crashcard.h): which files are evidence of a crash, which is newest, and
// when the player is told. Pure over names, times and sizes; scan() is checked against a real temporary folder.
#include "crashcard.h"
#include <chrono>
#include <filesystem>
#include <string>
#include <vector>
#define TEST_LABEL "launcher crashcard"
#include "../common/test_support.h"
namespace fs=std::filesystem;
namespace cc=launcher::crashcard;
using testsup::write_file;

static cc::File file(const std::string& name,long long ms,long long size,bool game=false){cc::File f;f.name=name;f.modifiedMs=ms;f.size=size;f.inGameFolder=game;return f;}

int main(){
    const long long H=3600LL*1000,NOW=1781000000000LL;   // an arbitrary "now"
    const std::string crash="20261209-140301_game_p4242.crash",dump="20261209-140301_proxy_p4242.dmp";

    // ---- which names are the game's crash records
    CHECK(cc::isGameCrashRecord(crash)&&cc::isGameCrashRecord(dump)&&cc::isGameCrashRecord("20261209-140301_game_p7.dmp"));
    CHECK(cc::isGameCrashRecord("crash-4242-132800000000000000.dmp"));                          // the legacy proxy dump
    CHECK(!cc::isGameCrashRecord("20261209-140301_launcher_p4242.crash"));                      // the launcher's own crash is not the game's
    CHECK(!cc::isGameCrashRecord("20261209-140301_world_p4242.crash"));                         // nor the server's
    CHECK(!cc::isGameCrashRecord("20261209-140301_game_p4242.log")&&!cc::isGameCrashRecord("20261209-140301_game_p4242.flight-3.txt"));
    CHECK(!cc::isGameCrashRecord("20261209-140301_game_p.crash")&&!cc::isGameCrashRecord("20261209-140301_game_px1.crash"));
    CHECK(!cc::isGameCrashRecord("crash-4242.log")&&!cc::isGameCrashRecord("mod-1.dmp")&&!cc::isGameCrashRecord("error.txt"));
    CHECK(cc::isTestName("crash-4242-test.dmp")&&cc::isTestName("20261209-140301_game_p1-test.crash")&&cc::isTestName("TEST_crash.dmp"));
    CHECK(!cc::isTestName(crash)&&!cc::isTestName("crash-4242-contest.dmp"));

    // ---- the newest evidence
    {   auto ev=cc::newest({});
        CHECK(ev.newestMs==0&&ev.what.empty());
        ev=cc::newest({file(crash,NOW-5*H,40),file(dump,NOW-2*H,2048),file("20261208-010101_game_p1.crash",NOW-30*H,40)});
        CHECK(ev.newestMs==NOW-2*H&&ev.what=="a crash record of the game with the mod ("+dump+")");
        // error.txt of the game, newer than the records
        ev=cc::newest({file(dump,NOW-2*H,2048),file("error.txt",NOW-H,900,true)});
        CHECK(ev.newestMs==NOW-H&&ev.what=="the game's crash report (error.txt)");
        // and older than them
        ev=cc::newest({file(dump,NOW-2*H,2048),file("error.txt",NOW-3*H,900,true)});
        CHECK(ev.newestMs==NOW-2*H);
        // the same time: the first one stays, whatever the order
        ev=cc::newest({file(dump,NOW-H,10),file("error.txt",NOW-H,10,true)});
        CHECK(ev.what.find(dump)!=std::string::npos);
        // an empty dump or marker, and a test file, are no crash
        ev=cc::newest({file(dump,NOW-H,0),file("error.txt",NOW-H,0,true),file("crash-4242-test.dmp",NOW-H,2048)});
        CHECK(ev.newestMs==0);
        // a test file newer than a real one does not hide it
        ev=cc::newest({file(crash,NOW-5*H,40),file("crash-9-test.dmp",NOW-H,2048)});
        CHECK(ev.newestMs==NOW-5*H);
        // error.txt is the game's only beside ds.exe; the launcher's own and another crash are not
        ev=cc::newest({file("error.txt",NOW-H,10,false),file("20261209-140301_launcher_p1.crash",NOW-H,10),file("ds.exe",NOW-H,10,true)});
        CHECK(ev.newestMs==0);
    }
    // ---- when the card is shown
    {   cc::Evidence ev;ev.newestMs=NOW-2*H;ev.what="the game's crash report (error.txt)";
        auto card=cc::decide(ev,0,NOW,false,0);
        CHECK(card.show&&card.newestMs==ev.newestMs);
        CHECK(card.text.find("DEATH STRANDING crashed (")==0&&card.text.find("the game's crash report (error.txt)")!=std::string::npos&&card.text.find("Send diagnostics")!=std::string::npos);
        CHECK(!cc::decide(cc::Evidence{},0,NOW,false,0).show);                         // nothing found
        CHECK(!cc::decide(ev,ev.newestMs,NOW,false,0).show);                           // acknowledged: once per crash
        CHECK(!cc::decide(ev,ev.newestMs+1,NOW,false,0).show);
        CHECK(cc::decide(ev,ev.newestMs-1,NOW,false,0).show);                          // a newer crash after the acknowledged one
        CHECK(!cc::decide(ev,0,NOW,true,0).show);                                      // the game still runs
        CHECK(cc::decide(ev,0,NOW,false,0,10*H).show);
        cc::Evidence old;old.newestMs=NOW-cc::DefaultMaxAgeMs-1;old.what="x";
        CHECK(!cc::decide(old,0,NOW,false,0).show);                                    // a crash from long ago is not news
        old.newestMs=NOW-cc::DefaultMaxAgeMs;
        CHECK(cc::decide(old,0,NOW,false,0).show);
    }
    // ---- the time in the sentence: local time
    {   CHECK(cc::clockText(0,0)=="1970-01-01 00:00");
        CHECK(cc::clockText(1796825040000LL,0)=="2026-12-09 14:04");                    // 2026-12-09 14:04:00 UTC
        CHECK(cc::clockText(1796825040000LL,10*3600)=="2026-12-10 00:04");             // UTC+10 crosses midnight
        CHECK(cc::clockText(1796825040000LL,-14*3600)=="2026-12-09 00:04");
        CHECK(cc::clockText(951782400000LL,0)=="2000-02-29 00:00");                    // a leap day
        cc::Evidence ev;ev.newestMs=1796825040000LL;ev.what="x";
        CHECK(cc::decide(ev,0,ev.newestMs+H,false,10*3600).text.find("2026-12-10 00:04")!=std::string::npos);
    }
    // ---- scan: the folders as they are on disk
    {   testsup::TempDir dir("crashcard");
        auto data=dir.path/"data",game=dir.path/"game";
        write_file(data/"logs"/crash,"unhandled exception\n");
        write_file(data/"logs"/"20261209-140301_game_p4242.log","1 2 3 text\n");
        write_file(data/"logs"/"20261209-140301_launcher_p1.crash","unhandled exception\n");
        write_file(data/"logs"/"crash-9-test.dmp","MDMP");
        write_file(data/"redirect-data"/"crash-4242-1.dmp","MDMP");
        write_file(data/"redirect-data"/"settings.cfg","x");
        write_file(game/"error.txt","An Access Violation\n");
        write_file(game/"ds.exe","x");
        fs::create_directories(data/"logs"/"20261209-140302_game_p1.crash");               // a folder with a crash name
        auto files=cc::scan(data,game);
        auto find=[&](const std::string& n,bool g)->const cc::File*{for(auto& f:files)if(f.name==n&&f.inGameFolder==g)return &f;return nullptr;};
        CHECK(find(crash,false)&&find("crash-4242-1.dmp",false)&&find("error.txt",true));
        CHECK(!find("20261209-140301_game_p4242.log",false)&&!find("settings.cfg",false)&&!find("ds.exe",true)&&!find("20261209-140302_game_p1.crash",false));
        CHECK(find(crash,false)&&find(crash,false)->size==long(std::string("unhandled exception\n").size()));
        auto nowMs=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        CHECK(find("error.txt",true)&&find("error.txt",true)->modifiedMs>nowMs-60000&&find("error.txt",true)->modifiedMs<=nowMs+60000);
        auto ev=cc::newest(files);
        CHECK(ev.newestMs>nowMs-60000&&!ev.what.empty());
        // a file time set by hand: the newest one is found
        fs::last_write_time(game/"error.txt",fs::file_time_type::clock::now()-std::chrono::hours(3));
        fs::last_write_time(data/"logs"/crash,fs::file_time_type::clock::now()-std::chrono::hours(2));
        fs::last_write_time(data/"redirect-data"/"crash-4242-1.dmp",fs::file_time_type::clock::now()-std::chrono::hours(5));
        ev=cc::newest(cc::scan(data,game));
        CHECK(ev.what.find(crash)!=std::string::npos&&ev.newestMs<nowMs-2*H+60000&&ev.newestMs>nowMs-2*H-60000);
        // missing folders contribute nothing
        CHECK(cc::scan(dir.path/"nowhere",dir.path/"nowhere2").empty()&&cc::scan(dir.path/"nowhere",fs::path()).empty());
        // a game folder without error.txt
        CHECK(cc::scan(dir.path/"nowhere",data).empty());
    }
    {   // the refused modules of the crashed game's proxy log, named on the card
        CHECK(cc::pidOf("20261215-183444_game_p24240.crash")=="24240"&&cc::pidOf("20261215-183308_proxy_p4996.dmp")=="4996");
        CHECK(cc::pidOf("crash-4996-01dd8cc2bb31335d.log")=="4996"&&cc::pidOf("error.txt").empty()&&cc::pidOf("x_pabc.crash").empty());
        std::string log="1766 1 a MODULE_REQUEST\tW:\\Lib\\framepacer.dll\trequested=x\n"
                        "1767 1 b MODULE_REFUSE\tW:\\Lib\\framepacer.dll\trequest why=not on the list\n"
                        "1768 1 c MODULE_REFUSE\tW:\\Lib\\framepacer.dll\trequest why=not on the list\n"
                        "1769 1 d MODULE_REFUSE\tC:\\Tools\\hook.dll\trequest\r\n";
        auto refused=cc::refusedModules(log);
        CHECK(refused.size()==2&&refused[0]=="W:\\Lib\\framepacer.dll"&&refused[1]=="C:\\Tools\\hook.dll");
        CHECK(cc::refusedModules(log,1).size()==1&&cc::refusedModules("MODULE_ALLOW\tx.dll\n").empty());
        auto note=cc::refusedNote(refused);
        CHECK(note.find("framepacer.dll, C:\\Tools\\hook.dll")!=std::string::npos&&note.find("extra-modules.txt")!=std::string::npos);
        CHECK(cc::refusedNote({}).empty());
    }
    return failures?1:0;
}
