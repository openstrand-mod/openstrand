// Game-free oracle for playthroughs.{h,cpp}: the save header, the decisions, and every change of the store in a
// temporary tree, with a file system that fails (or "crashes") at every single operation of a change and a fresh store
// that must finish or undo it without losing a save. MUTANT_PT_* builds of playthroughs.cpp must fail here.
#include "playthroughs.h"
#include "saves.h"
#include "saves_vectors.h"
#include "swallow.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <unistd.h>
#include "../common/test_support.h"
#include "../common/test_support.h"
namespace fs=std::filesystem;
// The launcher's atomicWrite (core.cpp) without the rest of core.cpp: this test links only the save code.
namespace launcher {void atomicWrite(const fs::path& path,const std::string& bytes){
    fs::create_directories(path.parent_path());auto temp=path;temp+=".tmp";
    {std::ofstream f(temp,std::ios::binary|std::ios::trunc);f.write(bytes.data(),std::streamsize(bytes.size()));if(!f)throw std::runtime_error("write failed");}
    fs::rename(temp,path);}}
using namespace launcher::playthroughs;
namespace sv=launcher::saves;
template<class F> static bool throws(F f){try{f();}catch(const std::exception&){return true;}return false;}
#define VEC(v) std::string(v,sizeof(v)-1)

static std::string get(const fs::path& p){std::ifstream f(p,std::ios::binary);return std::string((std::istreambuf_iterator<char>(f)),{});}
static std::string pct(const std::string& s){std::string o;char b[4];for(unsigned char c:s){if(isalnum(c)||c=='-'||c=='.'||c==':')o+=char(c);else{std::snprintf(b,sizeof b,"%%%02X",c);o+=b;}}return o;}
// A checkpoint with the header the game writes (Title, SubTitle, Detail, UserParam, ModificationTime). `tag` makes the
// bytes distinct; the block is the vector's, so the file is valid and signed for the vector's account.
static std::string mk(const std::string& title,const std::string& detail,unsigned long long ticks,int tag=0) {
    std::string a=VEC(VectorA);size_t meta=std::stoul(a.substr(0,8)),picture=std::stoul(a.substr(8,8));
    std::string block=a.substr(24+meta+picture),pic=a.substr(24+meta,picture);
    std::mt19937 r(unsigned(tag)*7919u+1);for(int i=0;i<tag%50+1;++i)block+=char(r());
    std::string m="[Slot]\r\nTitle                           = "+pct(title)+"\r\nSubTitle                        = DEATH STRANDING DIRECTOR'S CUT - Manual save\r\n"
                  "Detail                          = "+pct(detail)+"\r\nUserParam                       = #004356D3\r\nModificationTime                = "+std::to_string(ticks)+"\r\n";
    std::string out;for(size_t v:{m.size(),pic.size(),block.size()}){auto t=std::to_string(v);t.resize(8,'\0');out+=t;}
    return out+m+pic+block;
}
static const unsigned long long Ticks=63929688374000000ull;   // 2026-11 in the header's microseconds since year 1
static std::string save(int hours,int tag) {
    char t[64];std::snprintf(t,sizeof t,"Order In Progress: No. %d \"Delivery\" - %d:05:09",tag,hours);
    return mk(t,"First line\nLake Knot City",Ticks,tag);
}

// ---- a file system that fails ----
struct TestFs:Fs {
    long ops=0,failAt=-1;bool dead=false,crash=true;int renames=0;
    bool corruptCopy=false,corruptWrite=false;   // bytes that come out different (a full disk, a bad write)
    std::function<bool(const fs::path&,const fs::path&)> lock;   // rename refused for this pair (a scanner holds a file)
    void tick(){if(dead)throw std::runtime_error("the process is gone");++ops;if(ops==failAt){if(crash)dead=true;throw std::runtime_error("injected failure");}}
    void rename(const fs::path& a,const fs::path& b) override{tick();if(lock&&lock(a,b))throw std::runtime_error("locked");++renames;Fs::rename(a,b);}
    void write(const fs::path& f,const std::string& s) override{tick();Fs::write(f,corruptWrite&&f.filename()=="checkpoint.dat"?"bad readback":s);}
    void makeDirs(const fs::path& p) override{tick();Fs::makeDirs(p);}
    void copyTree(const fs::path& a,const fs::path& b) override{tick();Fs::copyTree(a,b);if(corruptCopy)for(auto& e:fs::recursive_directory_iterator(b))if(e.is_regular_file()){std::ofstream f(e.path(),std::ios::binary|std::ios::trunc);f<<"cut short";}}
    void removeAll(const fs::path& p) override{tick();Fs::removeAll(p);}
};

struct World {
    fs::path data;int64_t time=1800000000;int counter=0;bool running=false;TestFs fs_;
    fs::path tree() const{return data/"redirect-data"/"local"/"kojimaproductions"/"deathstrandingdc";}
    explicit World(const std::string& name){
        char b[]="/tmp/ptXXXXXX";(void)b;
        data=fs::temp_directory_path()/("openstrand-pt-"+std::to_string(getpid())+"-"+name);fs::remove_all(data);fs::create_directories(data);
    }
    ~World(){std::error_code ec;fs::remove_all(data,ec);}
    Config cfg(Fs* f=nullptr){
        Config c;c.data=data;c.gameRunning=[this]{return running;};c.fs=f?f:&fs_;
        c.clock=[this]{return time+=7;};c.newId=[this]{char b[32];std::snprintf(b,sizeof b,"p-%012x",unsigned(++counter));return std::string(b);};
        return c;
    }
};
// The first player's saves: two accounts, a profile and a folder that is not a checkpoint.
static void populate(World& w) {
    auto t=w.tree();
    testsup::write_file(t/"1001"/"manualsave0"/"checkpoint.dat",save(10,1));testsup::write_file(t/"1001"/"autosave1"/"checkpoint.dat",save(11,2));
    testsup::write_file(t/"1001"/"profile"/"profile.dat",VEC(VectorProfile));testsup::write_file(t/"1001"/"notes.txt","keep");
    testsup::write_file(t/"2002"/"quicksave3"/"checkpoint.dat",save(3,3));
}
static std::map<std::string,std::string> files(const fs::path& dir,bool all=true) {   // relative path -> bytes
    std::map<std::string,std::string> out;std::error_code ec;
    if(!fs::exists(dir,ec))return out;
    for(fs::recursive_directory_iterator it(dir,ec),end;!ec&&it!=end;it.increment(ec))
        if(it->is_regular_file(ec)&&(all||it->path().filename()=="checkpoint.dat"))out[fs::relative(it->path(),dir).generic_string()]=get(it->path());
    return out;
}
static std::multiset<std::string> allCheckpoints(const fs::path& data) {
    std::multiset<std::string> out;
    for(auto& [name,bytes]:files(data))if(name.size()>=14&&name.compare(name.size()-14,14,"checkpoint.dat")==0)out.insert(bytes);
    return out;
}
static bool conserved(const std::multiset<std::string>& before,const fs::path& data) {   // every save that existed still exists somewhere
    auto now=allCheckpoints(data);
    for(auto it=before.begin();it!=before.end();it=before.upper_bound(*it))if(now.count(*it)<before.count(*it)&&now.count(*it)<1)return false;
    return true;
}

// ---------------------------------------------------------------------------------------------------------
static void header() {
    CHECK(playSecondsOfTitle("Order No. 7 - 28:51:39")==28*3600+51*60+39);
    CHECK(playSecondsOfTitle("Entrega: n\xc2\xba 248 \"x - y\" - 161:01:54")==161*3600+60+54);
    CHECK(playSecondsOfTitle("Order - 0:00:05")==5&&playSecondsOfTitle("Order - 1234:00:00")==1234*3600);
    for(auto bad:{"","Order No. 7: \xc3\xa9t\xc3\xa9","Order 3 12:30:45","Order - 12:30","Order - 12:61:00","Order - 12:30:61","Order - a:30:00","Order - 12:3:00","Order - 12345:00:00","Order - 1:2:3:4","Order - "})
        CHECK(playSecondsOfTitle(bad)==-1);
    auto s=summaryOf(mk("Entrega: n\xc2\xba 248 \"A - B\" - 28:51:39","Conecte\nCentro de distribui\xc3\xa7\xc3\xa3o, sul de Lake Knot City",63808113983000000ull));
    CHECK(s.known&&s.playSeconds==28*3600+51*60+39&&s.title.find("n\xc2\xba 248")!=std::string::npos&&s.place=="Centro de distribui\xc3\xa7\xc3\xa3o, sul de Lake Knot City");
    CHECK(s.savedAt>1600000000&&s.savedAt<1700000000);   // 2023
    for(auto& x:std::vector<std::pair<std::string,std::string>>{{"Find shelter from the rain.","Find shelter from the rain"},{"\xe9\x9b\xa8\xe3\x80\x82","\xe9\x9b\xa8"},{"Wait...","Wait..."},{".","."}})
        CHECK(summaryOf(mk("Order In Progress: No. 1 \"A\" - 0:09:18","Conecte\n"+x.first,63808113983000000ull)).place==x.second);   // what to do next is a sentence, and stands in ours
    CHECK(summaryOf(mk("Order - 1:10:28","d",63929698044000000ull)).savedAt==1794101244);   // a value read off a real save: microseconds since year 1
    auto longTitle=std::string(300,'x')+" - 99:00:01";   // longer than saves::TitleMax: the header's own title is read, not Info's cut one
    CHECK(summaryOf(mk(longTitle,"d",Ticks)).playSeconds==99*3600+1);
    auto v=summaryOf(VEC(VectorA));CHECK(v.known&&v.title=="Order No. 7: \xc3\xa9t\xc3\xa9"&&v.playSeconds==-1&&v.savedAt==0&&v.place.empty());
    CHECK(throws([]{summaryOf(VEC(VectorProfile));})&&throws([]{summaryOf("junk");}));
    CHECK(fingerprint("abc")==fingerprint("abc")&&fingerprint("abc")!=fingerprint("abd")&&fingerprint("abc").size()>9);
}
static void decisions() {
    Summary m10,m5,m20,unk;m10.known=m5.known=m20.known=unk.known=true;m10.playSeconds=36000;m5.playSeconds=18000;m20.playSeconds=72000;
    Offer o;o.present=true;o.fingerprint="aa-1";o.host=m10;
    CHECK(compare(m20,m10)==Ahead::MineAhead&&compare(m10,m10)==Ahead::Equal&&compare(m5,m10)==Ahead::HostAhead&&compare(unk,m10)==Ahead::Unknown&&compare(Summary{},m10)==Ahead::Unknown);
    // no offer
    CHECK(decide(Start::HostFirst,true,Offer{},"",m10).choice==Choice::UseMine);
    // no progress of mine: the host's save, unless the player chose their own or to be asked
    for(auto s:{Start::HostFirst,Start::HostAlways}){auto d=decide(s,false,o,"",Summary{});CHECK(d.choice==Choice::TakeHost&&d.keepHistory&&!d.report);}
    CHECK(decide(Start::Mine,false,o,"",Summary{}).choice==Choice::UseMine);
    CHECK(decide(Start::Ask,false,o,"",Summary{}).choice==Choice::Ask);
    // host_first: the first time with progress of mine
    CHECK(decide(Start::HostFirst,true,o,"",m5).choice==Choice::TakeHost);            // host further ahead
    CHECK(decide(Start::HostFirst,true,o,"",m10).choice==Choice::TakeHost);           // equal
    {auto d=decide(Start::HostFirst,true,o,"",m20);CHECK(d.choice==Choice::WarnMineAhead&&d.ahead==Ahead::MineAhead&&!d.reason.empty()&&d.mine.playSeconds==72000&&d.host.playSeconds==36000);}
    {auto d=decide(Start::HostFirst,true,o,"",unk);CHECK(d.choice==Choice::Ask);}     // not comparable: never silently
    {auto h=o;h.host=unk;auto d=decide(Start::HostFirst,true,h,"",m20);CHECK(d.choice==Choice::Ask);}
    CHECK(decide(Start::HostFirst,true,o,"aa-0",m5).choice==Choice::UseMine);          // took one before: mine from now on
    CHECK(decide(Start::HostFirst,true,o,"aa-1",m5).choice==Choice::UseMine);
    // mine / ask
    CHECK(decide(Start::Mine,true,o,"",m5).choice==Choice::UseMine);
    {auto d=decide(Start::Ask,true,o,"",m20);CHECK(d.choice==Choice::Ask&&d.mine.playSeconds==72000&&d.host.playSeconds==36000);}
    // host_always: takes, keeps history and reports when mine may be further ahead
    {auto d=decide(Start::HostAlways,true,o,"aa-0",m20);CHECK(d.choice==Choice::TakeHost&&d.keepHistory&&d.report&&d.ahead==Ahead::MineAhead);}
    {auto d=decide(Start::HostAlways,true,o,"",unk);CHECK(d.choice==Choice::TakeHost&&d.keepHistory&&d.report);}
    {auto d=decide(Start::HostAlways,true,o,"",m5);CHECK(d.choice==Choice::TakeHost&&!d.report);}
    for(auto name:{"host_first","host_always","mine","ask"})CHECK(std::string(text(*startFrom(name)))==name);
    CHECK(!startFrom("x")&&!kindFrom("x")&&*kindFrom("own")==Kind::Own&&*kindFrom("shared")==Kind::Shared);
}
static void names() {
    CHECK(Store::validId("p-0123456789ab")&&!Store::validId("p-0123456789AB")&&!Store::validId("p-0123456789a")&&!Store::validId("../0123456789ab")&&!Store::validId("p-../..456789a")&&!Store::validId(""));
    CHECK(Store::validServerId("0123456789abcdef")&&Store::validServerId("a_b-C")&&!Store::validServerId("")&&!Store::validServerId("a/b")&&!Store::validServerId("..")&&!Store::validServerId(std::string(65,'a')));
    CHECK(Store::cleanName("  My \x01story\n ")=="My story"&&Store::cleanName("\x01\x02").empty()&&Store::cleanName(std::string(200,'a')).size()==NameMax);
    auto cut=Store::cleanName(std::string(59,'a')+"\xc3\xa9\xc3\xa9");CHECK(cut.size()<=NameMax&&(cut.empty()||(static_cast<unsigned char>(cut.back())&0xC0)!=0x80));
}

// ---- the store ----
// A failure the store carries on after (a game that cannot be looked for counts as running) leaves a line in the launcher's log.
static void swallowed_failures_are_logged() {
    World w("swallow");populate(w);
    std::vector<std::string> lines;launcher::swallowed().sink([&](const std::string& l){lines.push_back(l);});
    auto c=w.cfg();c.gameRunning=[]()->bool{throw std::runtime_error("process list unreadable");};
    Store s(c);s.open();
    CHECK(s.busy());   // unreadable process list: counted as running
    bool said=false;for(auto& l:lines)if(l.find("looking for the game")!=std::string::npos&&l.find("process list unreadable")!=std::string::npos)said=true;
    CHECK(said);
    launcher::swallowed().sink(nullptr);
}
static void first_run() {
    World w("first");populate(w);
    auto before=files(w.data);auto saves=allCheckpoints(w.data);
    Store s(w.cfg());s.open();
    CHECK(s.ok()&&s.error().empty()&&s.firstRun()&&s.list().size()==1);
    auto p=s.list()[0];
    CHECK(p.name=="My co-op story"&&p.kind==Kind::Own&&s.active()==p.id&&Store::validId(p.id));
    CHECK(p.last.known&&p.last.playSeconds==11*3600+5*60+9);   // the furthest of its saves
    auto after=files(w.data);after.erase("playthroughs/index.json");
    CHECK(after==before);                       // not a byte of the saves moved or changed
    CHECK(w.fs_.renames==0);
    {Store again(w.cfg());again.open();CHECK(again.ok()&&!again.firstRun()&&again.list().size()==1&&again.active()==p.id);}
    // an empty data folder: still a playthrough, no folder invented
    World e("empty");Store s2(e.cfg());s2.open();CHECK(s2.ok()&&s2.list().size()==1&&!s2.list()[0].last.known&&!s2.hasProgress(s2.active()));
}
static void create_and_names() {
    World w("create");populate(w);Store s(w.cfg());s.open();
    auto id=s.create("../../etc/passwd\n",Kind::Own);
    CHECK(Store::validId(id)&&s.get(id)->name=="../../etc/passwd"&&!fs::exists(w.data/"etc")&&!fs::exists(w.data/".."/".."/"etc"/"passwd.d"));
    CHECK(s.get(id)->start==Start::Mine&&s.get(id)->serverId.empty());
    auto sh=s.create("Alpha server",Kind::Shared,"0123456789abcdef");
    CHECK(s.get(sh)->start==Start::HostFirst&&s.get(sh)->serverId=="0123456789abcdef"&&s.get(sh)->kind==Kind::Shared);
    CHECK(throws([&]{s.create("x",Kind::Shared,"a/b");})&&throws([&]{s.create("x",Kind::Shared);})&&throws([&]{s.create("x",Kind::Own,"abc");})&&throws([&]{s.create("\x01",Kind::Own);}));
    CHECK(s.list().size()==3);
    s.rename(sh,"Friend's story");s.setStart(sh,Start::Ask);
    CHECK(s.get(sh)->name=="Friend's story"&&s.get(sh)->start==Start::Ask&&throws([&]{s.rename(sh,"  ");})&&throws([&]{s.rename("p-ffffffffffff","x");}));
    Store again(w.cfg());again.open();CHECK(again.list().size()==3&&again.get(sh)->name=="Friend's story"&&again.get(sh)->start==Start::Ask&&again.get(sh)->serverId=="0123456789abcdef");
}
static void unknown_fields_and_bad_files() {
    World w("fields");populate(w);
    {Store s(w.cfg());s.open();}
    auto index=w.data/"playthroughs"/"index.json";
    auto v=json::Parser::parse(get(index));
    v.set("future_setting",json::Value("keep me"));
    json::Value items=json::Value::array();
    for(auto& e:v.get("playthroughs").items()){auto x=e;x.set("future_tag",json::Value(42));items.push(x);}
    v.set("playthroughs",items);testsup::write_file(index,v.dump());
    {Store s(w.cfg());s.open();CHECK(s.ok());s.rename(s.active(),"Renamed");}
    auto after=json::Parser::parse(get(index));
    CHECK(after.get("future_setting").string()=="keep me"&&after.get("playthroughs").items()[0].get("future_tag").integer()==42&&after.get("playthroughs").items()[0].get("name").string()=="Renamed");
    // files this version must not touch: newer, corrupt, unsafe ids, unknown values
    auto saves=allCheckpoints(w.data);auto base=files(w.data);
    auto bad=[&](const std::string& text,const char* why){
        testsup::write_file(index,text);auto snapshot=files(w.data);
        Store s(w.cfg());s.open();
        CHECK(!s.ok()&&!s.error().empty());
        CHECK(throws([&]{s.create("x",Kind::Own);})&&throws([&]{s.activate("p-000000000001");})&&throws([&]{s.rename("p-000000000001","x");}));
        CHECK(files(w.data)==snapshot);   // nothing moved, nothing rewritten
        CHECK(conserved(saves,w.data));
        if(failures)std::fprintf(stderr,"  (%s)\n",why);
    };
    auto good=json::Parser::parse(get(index));
    {auto n=v;n.set("format",2);bad(n.dump(),"newer format");}
    bad("{not json","corrupt");bad("","empty");bad("[]","not an object");
    {auto n=v;n.set("format",0);bad(n.dump(),"format 0");}
    {auto n=v;n.set("active","p-0000000000aa");bad(n.dump(),"active not listed");}
    {auto n=v;json::Value it=json::Value::array();auto e=v.get("playthroughs").items()[0];e.set("id","../../outside");it.push(e);n.set("playthroughs",it);n.set("active","../../outside");bad(n.dump(),"unsafe id");}
    {auto n=v;json::Value it=json::Value::array();auto e=v.get("playthroughs").items()[0];it.push(e);it.push(e);n.set("playthroughs",it);bad(n.dump(),"duplicate");}
    {auto n=v;json::Value it=json::Value::array();auto e=v.get("playthroughs").items()[0];e.set("kind","weird");it.push(e);n.set("playthroughs",it);bad(n.dump(),"unknown kind");}
    {auto n=v;json::Value it=json::Value::array();auto e=v.get("playthroughs").items()[0];e.set("server_id","../x");it.push(e);n.set("playthroughs",it);bad(n.dump(),"unsafe server id");}
    (void)good;(void)base;
    // a missing index next to a journal is not a fresh start
    fs::remove(index);testsup::write_file(w.data/"playthroughs"/"journal.json","{}");
    {Store s(w.cfg());s.open();CHECK(!s.ok()&&!s.error().empty()&&!fs::exists(index));}
}

static void activation() {
    World w("activate");populate(w);
    Store s(w.cfg());s.open();auto A=s.active();
    auto setA=files(w.tree());auto saves=allCheckpoints(w.data);
    auto B=s.create("Second story",Kind::Own);
    // B has saves of its own, for one of the accounts
    auto bdir=w.data/"playthroughs"/B/"saves";
    testsup::write_file(bdir/"1001"/"manualsave2"/"checkpoint.dat",save(40,9));testsup::write_file(bdir/"1001"/"autosave5"/"checkpoint.dat",save(41,10));testsup::write_file(bdir/"3003"/"manualsave1"/"checkpoint.dat",save(5,11));
    auto setB=files(bdir);saves=allCheckpoints(w.data);
    CHECK(s.hasProgress(B)&&s.progress(B).playSeconds==41*3600+5*60+9);
    // refusals change nothing
    w.running=true;CHECK(throws([&]{s.activate(B);}));w.running=false;
    CHECK(files(w.tree())==setA&&files(bdir)==setB&&s.active()==A);
    CHECK(throws([&]{s.activate("p-ffffffffffff");})&&throws([&]{s.activate("../x");}));
    s.activate(A);   // already active: nothing
    CHECK(files(w.tree())==setA);
    // go
    s.activate(B);
    CHECK(s.active()==B&&s.error().empty());
    for(auto& [k,v]:setB)CHECK(files(w.tree()).count(k)&&files(w.tree())[k]==v);
    CHECK(!fs::exists(w.tree()/"1001"/"manualsave0")&&!fs::exists(w.tree()/"2002"/"quicksave3"));
    CHECK(get(w.tree()/"1001"/"profile"/"profile.dat")==VEC(VectorProfile)&&get(w.tree()/"1001"/"notes.txt")=="keep");   // settings and everything else stay shared
    auto outA=files(w.data/"playthroughs"/A/"saves");
    CHECK(outA.size()==3&&outA["1001/manualsave0/checkpoint.dat"]==save(10,1)&&outA["2002/quicksave3/checkpoint.dat"]==save(3,3));
    CHECK(!fs::exists(w.data/"playthroughs"/"journal.json"));
    CHECK(s.get(A)->last.known&&s.get(A)->last.playSeconds==11*3600+5*60+9&&s.get(B)->lastPlayed>0&&s.get(B)->last.playSeconds==41*3600+5*60+9);
    // and back
    s.activate(A);
    CHECK(files(w.tree())==setA&&files(bdir)==setB);
    Store again(w.cfg());again.open();CHECK(again.active()==A&&again.list().size()==2);
    CHECK(conserved(saves,w.data));
    // a set that is already stored where the active one must go (a returning player's earlier copy, an interrupted change's
    // leftover): the switch goes on, the stored copy is kept whole in kept/ and nothing is lost
    testsup::write_file(w.data/"playthroughs"/A/"saves"/"1001"/"manualsave0"/"checkpoint.dat","someone else's");
    s.activate(B);
    CHECK(s.active()==B&&s.error().empty());
    {auto kept=files(w.data/"playthroughs"/"kept");bool found=false,live=false;
     for(auto& [k,v]:kept){found|=v=="someone else's"&&k.find("manualsave0")!=std::string::npos;live|=v==save(10,1);}
     CHECK(found&&!live);   // the stored copy is there; the live one went to its place, not to kept/
     CHECK(files(w.data/"playthroughs"/A/"saves")["1001/manualsave0/checkpoint.dat"]==save(10,1));}   // the live save is the one now stored
    s.activate(A);CHECK(s.active()==A&&files(w.tree())==setA);
    fs::remove_all(w.data/"playthroughs"/"kept");fs::remove_all(w.data/"playthroughs"/A/"saves");
    auto snap=files(w.data);
    // a stored copy that is a link is not touched
    {auto o2=w.data/"outside2";testsup::write_file(o2/"checkpoint.dat","x");fs::create_directories(w.data/"playthroughs"/A/"saves"/"1001");
     fs::create_directory_symlink(o2,w.data/"playthroughs"/A/"saves"/"1001"/"manualsave0");
     auto before=files(w.data);CHECK(throws([&]{s.activate(B);})&&s.active()==A&&files(w.data)==before);
     fs::remove(w.data/"playthroughs"/A/"saves"/"1001"/"manualsave0");fs::remove_all(o2);fs::remove_all(w.data/"playthroughs"/A/"saves");snap=files(w.data);}
    // a linked folder in the active set, in the stored set, an account folder that is a link
    auto outside=w.data/"outside";testsup::write_file(outside/"checkpoint.dat","x");
    fs::create_directory_symlink(outside,w.tree()/"1001"/"autosave9");
    snap=files(w.data);CHECK(throws([&]{s.activate(B);})&&s.active()==A&&files(w.data)==snap);
    fs::remove(w.tree()/"1001"/"autosave9");
    fs::create_directory_symlink(outside,bdir/"1001"/"autosave9");
    CHECK(throws([&]{s.activate(B);})&&s.active()==A);
    fs::remove(bdir/"1001"/"autosave9");
    fs::create_directory_symlink(outside,bdir/"4004");
    CHECK(throws([&]{s.activate(B);})&&s.active()==A);
    fs::remove(bdir/"4004");
    {   // a hard-linked checkpoint file
        auto f=w.tree()/"1001"/"autosave8"/"checkpoint.dat";testsup::write_file(f,save(1,77));fs::create_hard_link(f,w.data/"hardlink.dat");
        CHECK(throws([&]{s.activate(B);})&&s.active()==A);fs::remove_all(w.tree()/"1001"/"autosave8");fs::remove(w.data/"hardlink.dat");
    }
    {auto nolink=w.data/"playthroughs"/B/"saves";(void)nolink;}
    s.activate(B);CHECK(s.active()==B);   // all clear again
    CHECK(conserved(saves,w.data));
}
static void imports_follow_the_active_set() {
    World w("import");populate(w);Store s(w.cfg());s.open();auto A=s.active();auto B=s.create("B",Kind::Own);
    // what importOrdinary writes into the active tree belongs to the active playthrough
    auto from=w.data/"ordinary"/"1001";testsup::write_file(from/"autosave3"/"checkpoint.dat",save(77,5));
    auto n=sv::importOrdinary(from,w.tree()/"1001",w.data/"backups"/"x");CHECK(n==1);
    s.refresh(A);CHECK(s.get(A)->last.playSeconds==77*3600+5*60+9);
    s.activate(B);s.activate(A);
    CHECK(fs::exists(w.tree()/"1001"/"autosave3"/"checkpoint.dat")&&get(w.tree()/"1001"/"autosave3"/"checkpoint.dat")==save(77,5));
}

// Every operation of a change is a place for it to stop. After each, a store started fresh must have finished or undone
// it: every save still somewhere, one playthrough active, no journal, the active tree exactly one of the two sets.
static void sweep(const char* name,const std::function<void(World&,Store&,std::string&,std::string&)>& build,
                  const std::function<void(Store&,const std::string&,const std::string&)>& change,
                  const std::function<bool(World&,Store&,const std::string&,const std::string&,bool&)>& consistent) {
    int stopped=0;
    for(long n=1;n<400;++n)for(bool crash:{true,false}) {
        World w(std::string("sweep-")+name);populate(w);
        std::string A,B;{Store s(w.cfg());s.open();build(w,s,A,B);}
        auto saves=allCheckpoints(w.data);
        w.fs_.ops=0;w.fs_.failAt=n;w.fs_.crash=crash;w.fs_.dead=false;
        bool failed=false;
        {Store s(w.cfg());s.open();w.fs_.ops=0;
         try{change(s,A,B);}catch(const std::exception&){failed=true;}}
        bool reached=w.fs_.ops>=n;
        w.fs_.failAt=-1;w.fs_.dead=false;
        Store fresh(w.cfg());fresh.open();
        bool ok=fresh.ok()&&fresh.error().empty();
        bool done=false;
        if(ok&&!consistent(w,fresh,A,B,done)){std::fprintf(stderr,"  %s: inconsistent after stopping at operation %ld (%s)\n",name,n,crash?"crash":"failure");ok=false;}
        if(!ok){std::fprintf(stderr,"playthroughs oracle: %s: not recovered after stopping at operation %ld (%s): %s\n",name,n,crash?"crash":"failure",fresh.error().c_str());++failures;}
        if(!conserved(saves,w.data)){std::fprintf(stderr,"playthroughs oracle: %s: a save was lost after stopping at operation %ld\n",name,n);++failures;}
        if(fs::exists(w.data/"playthroughs"/"journal.json")){std::fprintf(stderr,"playthroughs oracle: %s: journal left after %ld\n",name,n);++failures;}
        if(failed)++stopped;
        if(!reached){CHECK(!failed);break;}
        if(failures>20)return;
    }
    CHECK(stopped>=8);   // the sweep really did stop the change at many places
}
static void sweeps() {
    auto buildTwo=[](World& w,Store& s,std::string& A,std::string& B){
        A=s.active();B=s.create("B",Kind::Own);auto b=w.data/"playthroughs"/B/"saves";
        testsup::write_file(b/"1001"/"manualsave2"/"checkpoint.dat",save(40,9));testsup::write_file(b/"1001"/"autosave5"/"checkpoint.dat",save(41,10));testsup::write_file(b/"3003"/"manualsave1"/"checkpoint.dat",save(5,11));
    };
    // activate: the tree is the old set with that playthrough active, or the new set with the other
    std::string oldTree,oldB;
    sweep("activate",buildTwo,[](Store& s,const std::string&,const std::string& B){s.activate(B);},
        [&](World& w,Store& s,const std::string& A,const std::string& B,bool&){
            std::map<std::string,std::string> setA,setB;
            {World ref("ref");populate(ref);setA=files(ref.tree());}
            setB["1001/manualsave2/checkpoint.dat"]=save(40,9);setB["1001/autosave5/checkpoint.dat"]=save(41,10);setB["3003/manualsave1/checkpoint.dat"]=save(5,11);
            auto tree=files(w.tree(),false);auto trimmed=setA;for(auto it=trimmed.begin();it!=trimmed.end();)it=(it->first.find("checkpoint.dat")==std::string::npos)?trimmed.erase(it):std::next(it);
            auto inA=files(w.data/"playthroughs"/A/"saves"),inB=files(w.data/"playthroughs"/B/"saves");
            if(s.active()==A)return tree==trimmed&&inB==setB&&inA.empty();
            if(s.active()==B)return tree==setB&&inA==trimmed&&inB.empty();
            return false;});
    // the whole tree check must also keep the profile and notes
    // take host save into the active playthrough
    auto host=save(60,50);
    sweep("take",buildTwo,[host](Store& s,const std::string& A,const std::string&){s.takeHostSave(A,1001,host);},
        [&](World& w,Store& s,const std::string& A,const std::string&,bool&){
            auto mine=sv::resign(host,sv::userForAccount(1001));
            auto tree=files(w.tree(),false);
            auto h=s.history(A);
            bool tookIt=tree.count("1001/manualsave0/checkpoint.dat")&&tree["1001/manualsave0/checkpoint.dat"]==mine&&!tree.count("1001/autosave1/checkpoint.dat");
            bool untouched=tree.size()==3&&tree["1001/manualsave0/checkpoint.dat"]==save(10,1)&&tree["1001/autosave1/checkpoint.dat"]==save(11,2);
            bool profile=get(w.tree()/"1001"/"profile"/"profile.dat")==VEC(VectorProfile);
            if(tookIt)return profile&&h.size()==1&&files(w.data/"playthroughs"/A/"history"/h[0].name).size()==2+1&&s.get(A)->hostFingerprint==fingerprint(host);
            return untouched&&profile&&s.get(A)->hostFingerprint.empty();});
    // undo
    sweep("undo",[&](World& w,Store& s,std::string& A,std::string& B){buildTwo(w,s,A,B);s.takeHostSave(A,1001,host);},
        [](Store& s,const std::string& A,const std::string&){s.undo(A,1001);},
        [&](World& w,Store& s,const std::string& A,const std::string&,bool&){
            auto mine=sv::resign(host,sv::userForAccount(1001));auto tree=files(w.tree(),false);
            bool back=tree.size()==3&&tree["1001/manualsave0/checkpoint.dat"]==save(10,1)&&tree["1001/autosave1/checkpoint.dat"]==save(11,2)&&s.get(A)->hostFingerprint.empty();
            bool still=tree.size()==2&&tree["1001/manualsave0/checkpoint.dat"]==mine&&s.get(A)->hostFingerprint==fingerprint(host);
            return back||still;});
    // delete
    sweep("delete",buildTwo,[](Store& s,const std::string&,const std::string& B){s.remove(B);},
        [&](World& w,Store& s,const std::string&,const std::string& B,bool&){
            bool gone=!s.get(B)&&!fs::exists(w.data/"playthroughs"/B);bool there=s.get(B)&&fs::exists(w.data/"playthroughs"/B/"saves");
            return gone||there;});
    // take into an inactive playthrough
    sweep("take-inactive",buildTwo,[host](Store& s,const std::string&,const std::string& B){s.takeHostSave(B,1001,host);},
        [&](World& w,Store&,const std::string&,const std::string& B,bool&){
            auto mine=sv::resign(host,sv::userForAccount(1001));auto set=files(w.data/"playthroughs"/B/"saves",false);
            bool tookIt=set.count("1001/manualsave0/checkpoint.dat")&&set["1001/manualsave0/checkpoint.dat"]==mine&&!set.count("1001/manualsave2/checkpoint.dat");
            bool untouched=set.count("1001/manualsave2/checkpoint.dat")&&!set.count("1001/manualsave0/checkpoint.dat");
            return (tookIt||untouched)&&files(w.tree(),false).size()==3;});
}

static void locked_folders() {
    // A rename refused for one folder: the folder is copied, compared, put in place, and the original goes to kept\.
    {
        World w("locked");populate(w);Store s(w.cfg());s.open();auto A=s.active();auto B=s.create("B",Kind::Own);
        testsup::write_file(w.data/"playthroughs"/B/"saves"/"1001"/"manualsave2"/"checkpoint.dat",save(40,9));
        auto saves=allCheckpoints(w.data);auto setA=files(w.tree());
        w.fs_.lock=[](const fs::path& a,const fs::path& b){return a.filename()=="manualsave0"&&b.generic_string().find("/kept/")==std::string::npos;};   // only the direct move is refused
        s.activate(B);
        CHECK(s.active()==B&&s.error().empty());
        CHECK(get(w.data/"playthroughs"/A/"saves"/"1001"/"manualsave0"/"checkpoint.dat")==save(10,1));   // in place, byte for byte
        CHECK(!fs::exists(w.tree()/"1001"/"manualsave0")&&fs::exists(w.tree()/"1001"/"manualsave2"));
        bool kept=false;for(auto& [k,v]:files(w.data/"playthroughs"/"kept"))if(v==save(10,1))kept=true;
        CHECK(kept);   // the original was kept, not deleted
        CHECK(conserved(saves,w.data));
        (void)setA;
    }
    // the folder cannot be renamed at all (not even to kept\): the change is undone, nothing is lost
    {
        World w("locked2");populate(w);Store s(w.cfg());s.open();auto A=s.active();auto B=s.create("B",Kind::Own);
        testsup::write_file(w.data/"playthroughs"/B/"saves"/"1001"/"manualsave2"/"checkpoint.dat",save(40,9));
        auto saves=allCheckpoints(w.data);auto setA=files(w.tree());
        bool failed=false;
        // block the move to kept\ as well by refusing every rename out of the tree of that folder
        TestFs& f=w.fs_;int seen=0;
        f.lock=[&](const fs::path& a,const fs::path&){if(a.filename()=="manualsave0"){++seen;return true;}return false;};
        try{s.activate(B);}catch(const std::exception&){failed=true;}
        CHECK(failed&&s.active()==A);
        CHECK(files(w.tree())==setA);   // every folder where it was
        CHECK(!fs::exists(w.data/"playthroughs"/"journal.json")&&!fs::exists(w.data/"playthroughs"/A/"saves"/"1001"/"manualsave0"));
        CHECK(conserved(saves,w.data));
        Store again(w.cfg());again.open();CHECK(again.ok()&&again.error().empty()&&again.active()==A);
        w.fs_.lock=nullptr;again.activate(B);CHECK(again.active()==B);   // and it works once the lock is gone
        (void)seen;
    }
}
static void bad_copy_is_not_trusted() {
    // the rename is refused and the copy that stands in for it differs: it is thrown away, the original stays, nothing is lost
    World w("badcopy");populate(w);Store s(w.cfg());s.open();auto A=s.active();auto B=s.create("B",Kind::Own);
    testsup::write_file(w.data/"playthroughs"/B/"saves"/"1001"/"manualsave2"/"checkpoint.dat",save(40,9));
    auto saves=allCheckpoints(w.data);auto setA=files(w.tree());
    w.fs_.lock=[](const fs::path& a,const fs::path& b){return a.filename()=="manualsave0"&&b.generic_string().find("/kept/")==std::string::npos;};w.fs_.corruptCopy=true;
    CHECK(throws([&]{s.activate(B);})&&s.active()==A);
    CHECK(files(w.tree())==setA&&conserved(saves,w.data));
}
static void journals_are_not_trusted() {
    World w("journal");populate(w);{Store s(w.cfg());s.open();}
    testsup::write_file(w.data/"playthroughs"/"stray.txt","stray");   // exists, so a journal that names it would really move it
    auto snap=files(w.data);auto saves=allCheckpoints(w.data);
    auto j=w.data/"playthroughs"/"journal.json";
    for(auto text:{
        R"({"format":1,"op":"activate","time":1,"done":0,"steps":[["redirect-data/../../outside","playthroughs/p-000000000001/x"]],"active":"","patch":{},"remove":[]})",
        R"({"format":1,"op":"activate","time":1,"done":0,"steps":[["playthroughs/p-000000000001/x","/etc/x"]],"active":"","patch":{},"remove":[]})",
        R"({"format":1,"op":"activate","time":1,"done":0,"steps":[["playthroughs/stray.txt","other/moved.txt"]],"active":"","patch":{},"remove":[]})",
        R"({"format":1,"op":"activate","time":1,"done":0,"steps":[["playthroughs/stray.txt","playthroughs/../escaped.txt"]],"active":"","patch":{},"remove":[]})",
        R"({"format":1,"op":"activate","time":1,"done":0,"steps":[["other/x","playthroughs/y"]],"active":"","patch":{},"remove":[]})",
        R"({"format":1,"op":"activate","time":1,"done":0,"steps":[["playthroughs/a\\b","playthroughs/y"]],"active":"","patch":{},"remove":[]})",
        R"({"format":1,"op":"activate","time":1,"done":5,"steps":[],"active":"","patch":{},"remove":[]})",
        R"({"format":1,"op":"activate","time":1,"done":0,"steps":[],"active":"../x","patch":{},"remove":[]})",
        R"({"format":2,"steps":[]})","garbage"}) {
        testsup::write_file(j,text);Store s(w.cfg());s.open();
        CHECK(!s.error().empty()&&throws([&]{s.create("x",Kind::Own);}));
        auto now=files(w.data);now.erase("playthroughs/journal.json");auto base=snap;
        CHECK(now==base&&fs::exists(j)&&conserved(saves,w.data));
    }
    // an interrupted switch while the game runs waits
    testsup::write_file(j,R"({"format":1,"op":"activate","time":1,"done":0,"steps":[],"active":"","patch":{},"remove":[]})");
    w.running=true;{Store s(w.cfg());s.open();CHECK(!s.error().empty()&&fs::exists(j));}
    w.running=false;{Store s(w.cfg());s.open();CHECK(s.error().empty()&&!fs::exists(j)&&!s.note().empty());}
}

static void host_saves() {
    {World w("readback");populate(w);Store s(w.cfg());s.open();auto before=files(w.tree());w.fs_.corruptWrite=true;
     CHECK(throws([&]{s.takeHostSave(s.active(),1001,save(20,20));}));CHECK(files(w.tree())==before);}
    {   // the Epic copy's saves: redirect-data\locallow, the Epic account's folder, signed "epic_<id>" (docs/design/epic.md)
        World w("epic");
        const std::string text="0123456789abcdef0123456789abcdef";auto eid=*sv::epicAccount(text);
        auto tree=w.data/"redirect-data"/"locallow"/"kojimaproductions"/"deathstrandingdc";
        testsup::write_file(tree/text/"manualsave0"/"checkpoint.dat",save(10,1));
        auto c=w.cfg();c.store=[]{return sv::Store::Epic;};
        Store s(c);s.open();auto A=s.active();
        CHECK(s.ok()&&s.hasProgress(A));   // the active set is the locallow tree
        auto host=save(30,20);auto mine=sv::resign(host,sv::userFor(eid));
        CHECK(throws([&]{s.takeHostSave(A,sv::Account::unknownEpic(),host);}));
        auto r=s.takeHostSave(A,eid,host);
        CHECK(r.outcome==TakeResult::Installed&&r.moved==1);
        CHECK(get(tree/text/"manualsave0"/"checkpoint.dat")==mine&&sv::inspect(mine).user=="epic_"+text);
        CHECK(!fs::exists(w.data/"redirect-data"/"local"));   // nothing lands in the Steam copy's tree
        CHECK(s.stillHostCopy(A,eid)&&!s.stillHostCopy(A,1001)&&!s.stillHostCopy(A,sv::Account::unknownEpic())&&s.get(A)->takenEpic==text);
        {Store again(c);again.open();CHECK(again.stillHostCopy(A,eid)&&again.hostGeneration(A,eid)==fingerprint(host));}   // from the index
        CHECK(s.takeHostSave(A,eid,host).outcome==TakeResult::Unchanged);
        auto h=s.history(A);CHECK(h.size()==1&&h[0].account==eid&&h[0].account!=sv::Account(1001));
        {   // switching playthroughs moves the Epic folder like a Steam one
            auto B=s.create("Other",Kind::Own);s.activate(B);
            CHECK(!fs::exists(tree/text/"manualsave0")&&get(w.data/"playthroughs"/A/"saves"/text/"manualsave0"/"checkpoint.dat")==mine);
            s.activate(A);CHECK(get(tree/text/"manualsave0"/"checkpoint.dat")==mine);
        }
        CHECK(s.undo(A,eid)&&get(tree/text/"manualsave0"/"checkpoint.dat")==save(10,1)&&s.get(A)->takenEpic.empty()&&!s.stillHostCopy(A,eid));
    }
    {   // the Xbox app's copy: its package's folder, signed for the user its profile names (docs/design/xbox.md)
        World w("xbox");
        const std::string name="000900000123abcd_00000000000000000000000012abcdef",user="ms_0123456789abcdef0123456789abcdef";auto xid=*sv::xboxAccount(name,user);
        auto tree=w.data/"redirect-data"/"local"/"packages"/"kojimaproductionsco.ltd.dsdc_98qq2hk7wynyj"/"systemappdata"/"xgs";
        testsup::write_file(tree/name/"manualsave0"/"checkpoint.dat",save(10,1));
        auto c=w.cfg();c.store=[]{return sv::Store::Xbox;};
        Store s(c);s.open();auto A=s.active();CHECK(s.ok()&&s.hasProgress(A));
        auto host=save(30,20);auto mine=sv::resign(host,user);
        CHECK(throws([&]{s.takeHostSave(A,sv::Account::unknownXbox(),host);}));
        CHECK(s.takeHostSave(A,xid,host).outcome==TakeResult::Installed&&get(tree/name/"manualsave0"/"checkpoint.dat")==mine);
        CHECK(!fs::exists(w.data/"redirect-data"/"local"/"kojimaproductions"));   // nothing lands in the Steam copy's tree
        {Store again(c);again.open();CHECK(again.stillHostCopy(A,xid)&&!again.stillHostCopy(A,1001)&&again.get(A)->takenXbox==name);}
        auto h=s.history(A);CHECK(h.size()==1&&h[0].account==xid);
        {   // switching playthroughs moves the Xbox folder too
            auto B=s.create("Other",Kind::Own);s.activate(B);
            CHECK(!fs::exists(tree/name/"manualsave0")&&get(w.data/"playthroughs"/A/"saves"/name/"manualsave0"/"checkpoint.dat")==mine);
            s.activate(A);CHECK(get(tree/name/"manualsave0"/"checkpoint.dat")==mine);
        }
        CHECK(s.undo(A,xid)&&get(tree/name/"manualsave0"/"checkpoint.dat")==save(10,1)&&s.get(A)->takenXbox.empty());
        {Store again(c);again.open();CHECK(again.get(A)->takenXbox.empty()&&!again.stillHostCopy(A,xid));}
    }
    World w("host");populate(w);Store s(w.cfg());s.open();auto A=s.active();auto B=s.create("Friend",Kind::Shared,"0123456789abcdef");
    auto host=save(30,20);auto mine=sv::resign(host,sv::userForAccount(1001));
    auto saves=allCheckpoints(w.data);auto before=files(w.data);
    // refused: nothing changes
    std::string huge=host+std::string(MaxHostSave,'x');
    CHECK(throws([&]{s.takeHostSave(A,1001,"junk");})&&throws([&]{s.takeHostSave(A,1001,"");})&&throws([&]{s.takeHostSave(A,1001,huge);})
          &&throws([&]{s.takeHostSave(A,1001,VEC(VectorProfile));})&&throws([&]{s.takeHostSave(A,1001,host.substr(0,host.size()-9));})
          &&throws([&]{s.takeHostSave(A,0,host);})&&throws([&]{s.takeHostSave("p-ffffffffffff",1001,host);})&&throws([&]{s.takeHostSave("../x",1001,host);}));
    {auto x=host;x[0]='x';CHECK(throws([&]{s.takeHostSave(A,1001,x);}));}
    CHECK(files(w.data)==before);
    w.running=true;CHECK(throws([&]{s.takeHostSave(A,1001,host);}));CHECK(files(w.data)==before);   // the active saves, with the game running
    CHECK(!throws([&]{s.takeHostSave(B,1001,host);}));w.running=false;   // an inactive playthrough may take it
    auto inB=files(w.data/"playthroughs"/B/"saves");CHECK(inB.size()==1&&inB["1001/manualsave0/checkpoint.dat"]==mine);
    CHECK(files(w.tree(),false).size()==3);   // the active playthrough was not touched
    // into the active one: re-signed for the account, the earlier set in history, the profile stays
    auto r=s.takeHostSave(A,1001,host);
    CHECK(r.outcome==TakeResult::Installed&&r.moved==2&&!r.historyEntry.empty()&&r.replacedProgress);
    auto tree=files(w.tree(),false);
    CHECK(tree.size()==2&&tree["1001/manualsave0/checkpoint.dat"]==mine&&tree.count("2002/quicksave3/checkpoint.dat"));   // other accounts are not touched
    CHECK(sv::inspect(mine).user==sv::userForAccount(1001)&&sv::inspect(host).user!=sv::userForAccount(1001));
    auto h=s.history(A);CHECK(h.size()==1&&h[0].account==1001&&h[0].folders==2);
    auto hist=files(w.data/"playthroughs"/A/"history"/h[0].name);
    CHECK(hist["1001/manualsave0/checkpoint.dat"]==save(10,1)&&hist["1001/autosave1/checkpoint.dat"]==save(11,2));
    CHECK(get(w.tree()/"1001"/"profile"/"profile.dat")==VEC(VectorProfile));
    CHECK(s.get(A)->hostFingerprint==fingerprint(host)&&s.get(A)->takenAccount==1001);
    // newest of the playthrough: the file's time is now
    auto newest=sv::newest(w.tree()/"1001");CHECK(newest&&newest->folder=="manualsave0"&&newest->bytes==mine);
    // idempotent: the same save again, nothing changes (no rename, no new history entry)
    auto snap=files(w.data);int renames=w.fs_.renames;
    auto again=s.takeHostSave(A,1001,host);
    CHECK(again.outcome==TakeResult::Unchanged&&files(w.data)==snap&&w.fs_.renames==renames&&s.history(A).size()==1);
    // played on since: the save is taken again, what was played goes to history (and is not a copy of the host's)
    testsup::write_file(w.tree()/"1001"/"manualsave0"/"checkpoint.dat",save(31,21));
    auto played=s.takeHostSave(A,1001,host);
    CHECK(played.outcome==TakeResult::Installed&&played.replacedProgress&&s.history(A).size()==2);
    // the host's copy is told from a save the player has played on: the mod puts the player's own look back only over the first
    CHECK(s.stillHostCopy(A,1001)&&!s.stillHostCopy(A,2002)&&!s.stillHostCopy(A,0)&&!s.stillHostCopy("p-ffffffffffff",1001)&&s.stillHostCopy(B,1001));   // B took it too, and never played on it
    {auto asTaken=get(w.tree()/"1001"/"manualsave0"/"checkpoint.dat");
     testsup::write_file(w.tree()/"1001"/"manualsave0"/"checkpoint.dat",save(31,21));CHECK(!s.stillHostCopy(A,1001));   // saved over by play
     testsup::write_file(w.tree()/"1001"/"manualsave0"/"checkpoint.dat",asTaken);CHECK(s.stillHostCopy(A,1001));
     testsup::write_file(w.tree()/"1001"/"autosave1"/"checkpoint.dat",save(11,2));CHECK(!s.stillHostCopy(A,1001));   // a second save beside it: the player has saved
     fs::remove_all(w.tree()/"1001"/"autosave1");CHECK(s.stillHostCopy(A,1001));
     Store reopened(w.cfg());reopened.open();CHECK(reopened.stillHostCopy(A,1001));}   // known from the index, not only from memory
    // the host save's id the game's first hello carries: the take's fingerprint, only while the save is still the host's as taken
    {const auto fp=fingerprint(host);CHECK(!fp.empty()&&s.hostGeneration(A,1001)==fp&&s.hostGeneration(A,2002).empty()&&s.hostGeneration(A,0).empty()&&s.hostGeneration("p-ffffffffffff",1001).empty());
     auto asTaken=get(w.tree()/"1001"/"manualsave0"/"checkpoint.dat");
     testsup::write_file(w.tree()/"1001"/"manualsave0"/"checkpoint.dat",save(31,21));CHECK(s.hostGeneration(A,1001).empty());   // played on: the save is the player's own now
     testsup::write_file(w.tree()/"1001"/"manualsave0"/"checkpoint.dat",asTaken);CHECK(s.hostGeneration(A,1001)==fp);}
    // undo: the set before comes back, the one in place goes to history
    CHECK(s.undo(A,1001));
    tree=files(w.tree(),false);CHECK(tree.size()==2&&tree["1001/manualsave0/checkpoint.dat"]==save(31,21)&&s.history(A).size()==2);
    CHECK(s.undo(A,1001));   // the one before that: the player's own set
    tree=files(w.tree(),false);CHECK(tree["1001/manualsave0/checkpoint.dat"]==save(10,1)&&tree["1001/autosave1/checkpoint.dat"]==save(11,2)&&s.get(A)->hostFingerprint.empty());
    CHECK(!s.undo(A,4004));
    CHECK(conserved(saves,w.data));
    auto allNow=allCheckpoints(w.data);CHECK(allNow.count(mine)>=1&&allNow.count(save(31,21))>=1);   // nothing the undo replaced is lost
    // a take of another host save over a host save that was never played on: that set is a copy, not progress
    World v("host2");populate(v);Store s2(v.cfg());s2.open();auto P=s2.active();
    s2.takeHostSave(P,1001,save(30,20));auto r2=s2.takeHostSave(P,1001,save(31,21));
    CHECK(r2.outcome==TakeResult::Installed&&!r2.replacedProgress&&r2.moved==1);
}
static void history_pruning() {
    // 12 host saves in a row: only the first replaced the player's own set. Copies of host saves are pruned, the own set never.
    {
        World w("prune");populate(w);Store s(w.cfg());s.open();auto A=s.active();
        for(int i=0;i<12;++i)s.takeHostSave(A,1001,save(30+i,100+i));
        auto h=s.history(A);
        CHECK(int(h.size())==HistoryKeep);
        bool own=false;for(auto& c:allCheckpoints(w.data))if(c==save(10,1))own=true;
        CHECK(own);   // the oldest entry, the player's own set, is still there
        CHECK(std::count_if(h.begin(),h.end(),[](const HistoryEntry& e){return !e.disposable;})==1);
        CHECK(sv::newest(w.tree()/"1001")->bytes==sv::resign(save(41,111),sv::userForAccount(1001)));
    }
    // the player plays on between takes: every set is progress, so nothing is pruned
    {
        World w("prune2");populate(w);Store s(w.cfg());s.open();auto A=s.active();auto saves=allCheckpoints(w.data);
        for(int i=0;i<13;++i){s.takeHostSave(A,1001,save(30+i,100+i));testsup::write_file(w.tree()/"1001"/"manualsave0"/"checkpoint.dat",save(50+i,200+i));saves.insert(save(50+i,200+i));}
        CHECK(int(s.history(A).size())==13);
        CHECK(conserved(saves,w.data));
    }
}
static void delete_and_trash() {
    World w("delete");populate(w);Store s(w.cfg());s.open();auto A=s.active();auto B=s.create("B",Kind::Own);
    testsup::write_file(w.data/"playthroughs"/B/"saves"/"1001"/"manualsave2"/"checkpoint.dat",save(40,9));
    auto saves=allCheckpoints(w.data);
    CHECK(throws([&]{s.remove(A);})&&s.list().size()==2&&files(w.tree(),false).size()==3);
    CHECK(throws([&]{s.remove("p-ffffffffffff");}));
    s.remove(B);
    CHECK(s.list().size()==1&&!s.get(B)&&!fs::exists(w.data/"playthroughs"/B));
    bool trashed=false;for(auto& [k,v]:files(w.data/"playthroughs"/"trash"))if(v==save(40,9)&&k.rfind(B,0)==0)trashed=true;
    CHECK(trashed&&conserved(saves,w.data));
    Store again(w.cfg());again.open();CHECK(again.list().size()==1);
    // a playthrough that never had saves
    auto C=s.create("C",Kind::Own);s.remove(C);CHECK(s.list().size()==1);
}
// Fixes found by reading the code: each fails against its MUTANT_PT_* twin.
static void failed_take_leaves_no_history() {
    World w("orphan");populate(w);Store s(w.cfg());s.open();auto A=s.active();auto saves=allCheckpoints(w.data);
    s.takeHostSave(A,1001,save(30,20));
    CHECK(s.history(A).size()==1);
    // the second take fails and is rolled back after its history entry was written: that entry has no saves in it
    w.fs_.lock=[](const fs::path& a,const fs::path&){return a.filename()=="manualsave0";};
    CHECK(throws([&]{s.takeHostSave(A,1001,save(31,21));}));
    w.fs_.lock=nullptr;
    CHECK(s.history(A).size()==1);
    CHECK(s.undo(A,1001));   // goes back to the player's own set, not to the empty entry
    auto tree=files(w.tree(),false);
    CHECK(tree.size()==3&&tree["1001/manualsave0/checkpoint.dat"]==save(10,1)&&tree["1001/autosave1/checkpoint.dat"]==save(11,2));
    CHECK(conserved(saves,w.data));
}
static void linked_parents_and_lost_index() {
    World w("linkparent");populate(w);Store s(w.cfg());s.open();auto A=s.active();auto B=s.create("B",Kind::Own);
    testsup::write_file(w.data/"playthroughs"/B/"saves"/"1001"/"manualsave2"/"checkpoint.dat",save(40,9));
    auto saves=allCheckpoints(w.data);
    // the folder that holds the stored sets is a link (to a copy elsewhere): nothing moves
    auto real=w.data/"playthroughs"/B/"saves";auto elsewhere=w.data/"elsewhere";fs::rename(real,elsewhere);fs::create_directory_symlink(elsewhere,real);
    auto snap=files(w.data);
    CHECK(throws([&]{s.activate(B);})&&s.active()==A&&files(w.data)==snap);
    CHECK(throws([&]{s.takeHostSave(B,1001,save(30,20));})&&files(w.data)==snap);
    fs::remove(real);fs::rename(elsewhere,real);
    // the game's folder reached through a link
    auto local=w.data/"redirect-data"/"local";auto moved=w.data/"moved-local";fs::rename(local,moved);fs::create_directory_symlink(moved,local);
    snap=files(w.data);
    CHECK(throws([&]{s.activate(B);})&&s.active()==A&&files(w.data)==snap);
    CHECK(throws([&]{s.takeHostSave(A,1001,save(30,20));})&&files(w.data)==snap);
    fs::remove(local);fs::rename(moved,local);
    s.activate(B);CHECK(s.active()==B);
    CHECK(conserved(saves,w.data));
    // the list is gone but playthrough folders are there: not a fresh start (a fresh list would forget them)
    fs::remove(w.data/"playthroughs"/"index.json");snap=files(w.data);
    {Store t(w.cfg());t.open();CHECK(!t.ok()&&!t.error().empty()&&files(w.data)==snap&&conserved(saves,w.data));}
}
static void progress_reading() {
    World w("progress");populate(w);Store s(w.cfg());s.open();auto A=s.active();
    // the newest file names the title, the furthest play time counts for "ahead"
    fs::last_write_time(w.tree()/"1001"/"manualsave0"/"checkpoint.dat",fs::file_time_type::clock::now()-std::chrono::hours(5));
    auto p=s.progress(A);CHECK(p.known&&p.playSeconds==11*3600+5*60+9&&(p.title.find("No. 2")!=std::string::npos||p.title.find("No. 3")!=std::string::npos));
    testsup::write_file(w.tree()/"1001"/"autosave2"/"checkpoint.dat","garbage");   // a damaged file is passed over
    CHECK(s.progress(A).playSeconds==p.playSeconds);
}

int main() {
    header();decisions();names();
    first_run();swallowed_failures_are_logged();create_and_names();unknown_fields_and_bad_files();
    activation();imports_follow_the_active_set();
    journals_are_not_trusted();locked_folders();bad_copy_is_not_trusted();
    host_saves();history_pruning();delete_and_trash();failed_take_leaves_no_history();linked_parents_and_lost_index();progress_reading();
    sweeps();
    if(failures){std::fprintf(stderr,"playthroughs oracle: %d check(s) failed\n",failures);return 1;}
    std::puts("playthroughs oracle: ok");
    return 0;
}
