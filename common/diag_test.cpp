#include "diag_log.h"
#include "../mod/bugmark.h"
#include "../mod/config.h"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include "../common/test_support.h"

std::string read(const diag::fs::path& p){std::ifstream f(p,std::ios::binary);return {(std::istreambuf_iterator<char>(f)),{}};}
void put(const diag::fs::path& p,const std::string& text){std::ofstream(p,std::ios::binary)<<text;}
int main()try{
    unsigned hosted=0;const diag::Host host{&hosted,
        [](void* p,unsigned){++*static_cast<unsigned*>(p);return true;},
        [](void* p,const char*){++*static_cast<unsigned*>(p);return true;},
        [](void* p,const char*,uint64_t){++*static_cast<unsigned*>(p);},
        [](void* p,uint32_t,uint64_t,const char* from){if(from&&std::string(from)=="Ann")++*static_cast<unsigned*>(p);return true;},
        [](void* p){++*static_cast<unsigned*>(p);},
        [](void* p,bool){++*static_cast<unsigned*>(p);}};
    diag::Session bound;bound.Bind(&host);require_msg(bound.Open({},"game",5),"proxy hosts open");
    bound.Line("raw");bound.Flight("presence");bound.Bugmark(1,diag::UtcMs(),"Ann");bound.MarkCrashed();bound.Close();
    require_msg(hosted==6,"all diagnostics hosted outside redirection");
    auto root=diag::fs::temp_directory_path()/("ds-diag-test-"+std::to_string(diag::Pid()));
    diag::fs::remove_all(root);diag::fs::create_directories(root);
#ifndef _WIN32
    diag::fs::create_directory(root/"outside");diag::fs::create_directory_symlink(root/"outside",root/"alias");
    diag::Session unsafe;require_msg(!unsafe.Open(root/"alias"/"logs","world",5),"symlink path refused");
    require_msg(!diag::fs::exists(root/"outside"/"logs"),"no writes through symlink");
#endif
    uint32_t chain=diag::Basis;
    auto line=diag::FormatLine(chain,0,123,"Hello");
    // Independently computed FNV-1a test vector, including spaces and case.
    uint32_t expected=diag::Basis;for(unsigned char c:std::string("0 123 Hello")){expected^=c;expected*=16777619u;}
    require_msg(chain==expected&&line=="0 123 "+[] (uint32_t n){char b[9];std::snprintf(b,sizeof b,"%08x",n);return std::string(b);}(expected)+" Hello\n","chain format");
    auto before=chain;diag::FormatLine(chain,1,124,"hello");require_msg(chain!=before,"continued chain");
    uint32_t changed=diag::Basis;diag::FormatLine(changed,0,123,"hello");require_msg(changed!=expected,"case changes chain");
    auto dir=root/"prune";diag::fs::create_directory(dir);
    const std::string old="20260101-000000_game_p1",newer="20260102-000000_game_p2",crash="20250101-000000_game_p3",current="20260103-000000_game_p4";
    put(dir/(old+".log"),std::string(100,'a'));put(dir/(newer+".log"),std::string(100,'b'));
    put(dir/(crash+".log"),std::string(100,'c'));put(dir/(crash+".crash"),"crashed");put(dir/(crash+".dmp"),"dump");put(dir/(crash+".flight-1.txt"),"flight");
    put(dir/(current+".log"),std::string(100,'d'));put(dir/"foreign.txt",std::string(100,'x'));
    auto removed=diag::Prune(dir,320,current);
    require_msg(removed==1&&!diag::fs::exists(dir/(old+".log"))&&diag::fs::exists(dir/(newer+".log")),"oldest first");
    diag::Prune(dir,0,current);
    for(auto ext:{".log",".crash",".dmp",".flight-1.txt"})require_msg(diag::fs::exists(dir/(crash+ext)),"crashed run kept");
    require_msg(diag::fs::exists(dir/(current+".log"))&&diag::fs::exists(dir/"foreign.txt"),"current and foreign kept");
    require_msg(diag::KeyOf("20260101-000000_other_p1.log").empty()&&diag::KeyOf(old+".unrelated").empty(),"scope");
    for(auto kind:{"game","proxy","launcher","world","comfort"})require_msg(!diag::KeyOf(std::string("20260101-000000_")+kind+"_p1.log").empty(),"every program that keeps a log is known");
    auto logs=root/"logs";diag::Session session;
    require_msg(session.Open(logs,"game",5,700),"open");
    const std::string raw="user=Porter email=porter@example.invalid secret=example-token IPv4=192.0.2.9 UTF8=\xc3\xa9";
    require_msg(session.Line(raw),"raw line");
    session.Flight("expired presence",1000);session.Flight("PRESENCE fresh",61001);session.Flight("LINK fresh",61001);session.Flight("STATE fresh",61001);
    require_msg(session.Bugmark(17,61001),"flight file");
    auto flight=read(diag::fs::path(session.Base()).concat(".flight-17.txt"));
    require_msg(flight.find("expired")==std::string::npos&&flight.find("BUGMARK 17")!=std::string::npos&&flight.find("PRESENCE fresh")!=std::string::npos&&flight.find("LINK fresh")!=std::string::npos&&flight.find("STATE fresh")!=std::string::npos,"60-second flight");
    bool refused=false;for(unsigned i=0;i<30;++i)refused|=!session.Line(std::string(100,'x'));
    session.Flight(std::string(2000,'z'),61001);require_msg(session.Bugmark(18,61001),"large flight saved");
    require_msg(diag::fs::file_size(diag::fs::path(session.Base()).concat(".flight-18.txt"))<=700,"flight cap");
    diag::Prune(logs,0,"");
    require_msg(diag::fs::exists(diag::fs::path(session.Base()).concat(".log"))&&diag::fs::exists(diag::fs::path(session.Base()).concat(".flight-17.txt")),"active run and flight retained");
    session.Close();auto logPath=diag::fs::path(session.Base()).concat(".log");auto log=read(logPath);
    require_msg(refused&&diag::fs::file_size(logPath)<=700,"active cap");
    require_msg(log.find(raw)!=std::string::npos,"no redaction");
    require_msg(log.find("session end: clean exit")!=std::string::npos,"clean exit");
    require_msg(log.find("BUGMARK 17")!=std::string::npos,"bugmark in log");
    {   // A mark passed on from another player (group play): his name on the line and in the flight file.
        diag::Session other;require_msg(other.Open(root/"from","game",5),"open for a passed-on mark");
        other.Flight("PRESENCE other",61001);require_msg(other.Bugmark(19,61001,"Ann"),"passed-on flight file");
        auto f=read(diag::fs::path(other.Base()).concat(".flight-19.txt"));require_msg(f.rfind("BUGMARK 19 from Ann\n",0)==0&&f.find("PRESENCE other")!=std::string::npos,"passed-on flight header");
        other.Close();require_msg(read(diag::fs::path(other.Base()).concat(".log")).find(" BUGMARK 19 from Ann\n")!=std::string::npos,"passed-on mark in log");}
    diag::Session collision;require_msg(!collision.Open(logs,"game",5),"exclusive creation");
    diag::Session crashed;require_msg(crashed.Open(logs,"proxy",5),"crash session");crashed.MarkCrashed();crashed.Close();
    require_msg(diag::fs::exists(diag::fs::path(crashed.Base()).concat(".crash")),"marker");
    require_msg(read(diag::fs::path(crashed.Base()).concat(".log")).find("clean exit")==std::string::npos,"crash not clean");
    mod::bugmark::Button button;
    require_msg(!button.press(false,0),"idle key");auto mark=button.press(true,0);require_msg(mark&&*mark==1,"F2 edge");
    require_msg(!button.press(true,0),"held F2 fires once");button.press(false,0);auto second=button.press(true,0);require_msg(second&&*second==2,"next press");
    {   // Group play: 12 bits of the player's relay id, then the counter; two players' first marks differ.
        mod::bugmark::Button a,b;auto x=a.press(true,mod::bugmark::GroupPrefix(1),mod::bugmark::GroupBits),y=b.press(true,mod::bugmark::GroupPrefix(2),mod::bugmark::GroupBits);
        require_msg(x&&y&&*x!=*y&&(*x&0xfffff)==1&&(*x>>20)==mod::bugmark::GroupPrefix(1)&&mod::bugmark::GroupPrefix(1)<4096,"group mark numbers");}
    auto event=mod::bugmark::Encode(*mark);require_msg(event.type<=ds::CargoTypeMax&&mod::bugmark::Decode(event)==mark,"wire mark");
    event.item=0;require_msg(!mod::bugmark::Decode(event),"invalid mark");
    auto good=std::string(R"({"role":"host","peer":"127.0.0.1","slot":0,"peer_slot":1,"nickname":"test","provider":"synthetic","session":123)");
    require_msg(mod::parseConfig(good+"}").maxLogMb==200,"default cap");
    for(auto n:{5,200,2000})require_msg(mod::parseConfig(good+",\"max_log_mb\":"+std::to_string(n)+"}").maxLogMb==unsigned(n),"configured cap");
    for(auto n:{"0","4","2001","-1","true","\"200\"","2.5"}){bool bad=false;try{mod::parseConfig(good+",\"max_log_mb\":"+n+"}");}catch(...){bad=true;}require_msg(bad,"invalid cap refused");}
    for(auto key:{"passenger_key"}){bool bad=false;try{mod::parseConfig(good+",\""+key+"\":113}");}catch(...){bad=true;}require_msg(bad,"F2 reserved");}
    diag::fs::remove_all(root);std::cout<<"diagnostic oracles passed\n";return 0;
}catch(const std::exception& e){std::cerr<<"oracle: "<<e.what()<<'\n';return 1;}
