// The player's own gear over a start from somebody else's save, on the real save store: what the game is told at every start, and that nothing is
// owed twice or forgotten, whatever happens between a take and the first save.
#include "ownthings.h"
#include "playthroughs.h"
#include "saves_vectors.h"
#include <cstdio>
#include <fstream>
#include <set>
#include "../common/test_support.h"
namespace fs=std::filesystem;namespace gs=world::groupstory;namespace pt=launcher::playthroughs;
using namespace launcher;using namespace launcher::ownthings;
static std::string save(size_t n){auto a=std::string(VectorA,sizeof VectorA-1);size_t meta=std::stoul(a.substr(0,8)),picture=std::stoul(a.substr(8,8));auto block=a.substr(24+meta+picture)+std::string(8*n,char('a'+n%26));std::string out;
    for(size_t x:{meta,picture,block.size()}){auto s=std::to_string(x);s.resize(8,'\0');out+=s;}return out+a.substr(24,meta+picture)+block;}
static std::string slurp(const fs::path& p){std::ifstream f(p,std::ios::binary);return {std::istreambuf_iterator<char>(f),{}};}
static json::Value things(int n){auto v=json::Value::array();for(int i=0;i<n;++i){auto x=json::Value::object();x.set("hash",100+i);v.push(x);}return v;}
struct Player {
    fs::path root;int64_t now=1800000000;std::unique_ptr<pt::Store> store;std::string id;saves::Account account=uint32_t(76561);int files=0;
    explicit Player(const fs::path& dir):root(dir){pt::Config c;c.data=root;c.gameRunning=[]{return false;};c.clock=[this]{return now;};store=std::make_unique<pt::Store>(c);store->open();CHECK(store->ok());id=store->active();}
    Places at(const std::string& server="s1") const {return {root/"redirect-data"/"mod",store->setFolder(id)/account.folder(),root/"playthroughs"/id,id,server};}
    // The game wrote a save; `noted`: with a record of so many things (-1: nobody looked).
    void wrote(size_t which,int noted=-1,bool apart=true){++now;const auto f=at().account/("autosave"+std::to_string(files%10))/"checkpoint.dat";testsup::write_file(f,save(which));fs::last_write_time(f,fs::file_time_type::clock::now()+std::chrono::seconds(++files));
        if(noted<0)return;
        gs::Gears all;try{all=gs::gears(json::parse(slurp(at().mod/gs::GearFile)));}catch(const std::exception&){}
        gs::Gear g;g.hash=world::storysave::hash(save(which));g.items=things(noted);g.of=id;g.apart=apart;gs::note(all,g);testsup::write_file(at().mod/gs::GearFile,gs::document(all).dump());}
    // The launcher takes another player's save.
    bool take(size_t which,const std::string& choice="own",const std::string& server="s1"){++now;const auto b=before(at(server));store->takeHostSave(id,account,save(which));return taken(at(server),b,store->get(id)->hostFingerprint,choice,now);}
    void undo(){++now;const auto host=store->get(id)->hostFingerprint;CHECK(store->undo(id,account));undone(at(),host,now);}
    gs::Own start(const std::string& server="s1"){handOver(at(server));return gs::own(json::parse(slurp(at().mod/gs::OwnFile)));}
    void answer(const gs::Own& o,bool full=false){gs::OwnDone d;d.undo=o.undo;if(!full)d.batch=o.batch;testsup::write_file(at().mod/gs::OwnDoneFile,gs::document(d).dump());}
    std::string newest(){return world::storysave::hash(saves::newest(at().account)->bytes);}
};
static size_t many(const gs::Own& o){return o.items.items().size();}
int main(){
    char pattern[]="/tmp/ownthings-XXXXXX";const fs::path dir=mkdtemp(pattern);int n=0;const auto next=[&]{return dir/std::to_string(++n);};
    // Nothing owed: the game still learns which playthrough it plays. A first save, with nothing replaced, owes nothing.
    {Player p(next());auto o=p.start();CHECK(o.of==p.id&&!o.any()&&!before(p.at()).any());CHECK(!p.take(1)&&!p.start().any());}
    // Taken: owed until the server has given it; then named only while the save is still the one that was put in place.
    {Player p(next());p.wrote(1,5);CHECK(p.take(2));auto o=p.start();CHECK(o.batch!=""&&o.choice=="own"&&many(o)==5&&o.apart&&o.taken==p.newest()&&o.undo.empty());
     auto again=p.start();CHECK(again.batch==o.batch&&many(again)==5);                                        // the server was away
     p.answer(o,true);again=p.start();CHECK(again.batch==o.batch);                                            // it had no room
     CHECK(!p.start("s2").any());                                                                             // another server owes him nothing
     p.answer(o);again=p.start();CHECK(again.batch==o.batch);                                                 // given, and the game ended before it saved
     p.wrote(3,6);CHECK(!p.start().any());                                                                    // played on
     // The next catch-up is a take of its own, with what he has then.
     CHECK(p.take(4));again=p.start();CHECK(again.batch!=o.batch&&many(again)==6&&again.undo.empty());}
    // Nobody noted his things: nothing is owed, and he is told so.
    {Player p(next());p.wrote(1);const auto b=before(p.at());CHECK(b.any()&&!b.gear&&words(b,"own").find("not noted")!=std::string::npos);CHECK(!p.take(2)&&!p.start().any());}
    // The save he has already: nothing is taken.
    {Player p(next());p.wrote(1,5);p.take(2);const auto o=p.start();CHECK(!p.take(2)&&p.start().batch==o.batch);}
    // Undo before the server heard of it and after: it takes back whatever it did, until it says so.
    {Player p(next());p.wrote(1,5);p.take(2);auto o=p.start();p.answer(o);p.undo();auto u=p.start();CHECK(u.batch.empty()&&u.undo==std::vector<std::string>{o.batch});u=p.start();CHECK(u.undo.size()==1);p.answer(u);CHECK(!p.start().any());
     // Taken again: a new take with the same things, though the record of that save is long gone.
     fs::remove(p.at().mod/gs::GearFile);CHECK(p.take(2));auto t=p.start();CHECK(t.batch!=o.batch&&many(t)==5&&t.undo.empty());}
    // Two catch-ups with nobody playing in between: his things go over to the second, and the server takes back what it may have given for the first.
    {Player p(next());p.wrote(1,5);p.take(2);const auto a=p.start();CHECK(p.take(3));auto b=p.start();CHECK(b.batch!=a.batch&&many(b)==5&&b.undo==std::vector<std::string>{a.batch}&&b.taken==p.newest());
     p.answer(b);CHECK(p.start().undo.empty());
     // The second undone: the first one's save is back, nobody ever played it, and his things are owed for it once more.
     p.undo();auto c=p.start();CHECK(c.undo==std::vector<std::string>{b.batch}&&c.batch!=a.batch&&c.batch!=b.batch&&many(c)==5&&c.taken==p.newest());
     p.undo();c=p.start();CHECK(c.batch.empty()&&c.undo.size()==2);}
    // The same after the server gave them: they are with the group, and only the other player's things go.
    {Player p(next());p.wrote(1,5);p.take(2);p.answer(p.start());p.start();const auto b=before(p.at());CHECK(b.settled&&words(b,"own")=="Your own gear and your lockers stay yours.");CHECK(p.take(3));const auto o=p.start();CHECK(many(o)==0&&o.batch!=""&&o.undo.empty());}
    // A game that ended before it could look at its file: the record made when that save began, if the times fit and it is this playthrough's.
    {Player p(next());p.wrote(1,5);p.wrote(2);const auto now=[&](const std::string& of,int seconds){gs::Gear g;g.of=of;g.apart=false;g.items=things(7);testsup::write_file(p.at().mod/gs::GearNowFile,gs::gearNow(g).dump());
        fs::last_write_time(p.at().mod/gs::GearNowFile,fs::last_write_time(p.at().account/"autosave1"/"checkpoint.dat")-std::chrono::seconds(seconds));return before(p.at()).gear;};
     auto g=now(p.id,5);CHECK(g&&g->items.items().size()==7&&!g->apart);CHECK(!now(p.id,300)&&!now(p.id,-30)&&!now("p-other",5));now(p.id,5);CHECK(p.take(3));const auto o=p.start();CHECK(many(o)==7&&!o.apart);}
    // His choice goes with the take; anything else is the default.
    {Player p(next());p.wrote(1,1);p.take(2,"save");CHECK(p.start().choice=="save");}{Player p(next());p.wrote(1,1);p.take(2,"mine");CHECK(p.start().choice=="own");}
    // Long use: bounded, the newest take always there; and a damaged list owes nothing rather than something wrong.
    {Player p(next());std::set<std::string> names;for(int i=0;i<20;++i){p.wrote(size_t(100+2*i),3);CHECK(p.take(size_t(101+2*i)));const auto o=p.start();CHECK(o.batch!=""&&names.insert(o.batch).second);p.answer(o);}
     CHECK(json::parse(slurp(p.at().story/OwedFile)).get("takes").items().size()==EntriesMax);
     auto t=slurp(p.at().story/OwedFile);t.replace(t.find("settled"),7,"unknown");testsup::write_file(p.at().story/OwedFile,t);CHECK(!p.start().any());p.wrote(300,2);CHECK(p.take(301)&&many(p.start())==2);}
    {Player p(next());p.wrote(1,5);p.take(2);testsup::write_file(p.at().mod/gs::OwnDoneFile,"{\"format\":1,\"batch\":\"other\",\"undo\":[\"x\"]}");CHECK(p.start().batch!="");testsup::write_file(p.at().mod/gs::OwnDoneFile,"nonsense");CHECK(p.start().batch!="");}
    // The words before the question is answered.
    {Player p(next());p.wrote(1,5);++p.now;auto b=before(p.at());b.shared=false;p.store->takeHostSave(p.id,p.account,save(2));CHECK(!taken(p.at(),b,"x","own",p.now)&&!p.start().any()&&words(b,"own").find("does not share cargo")!=std::string::npos);}
    {Before b;CHECK(words(b,"own").empty());b.save="x";b.gear=Gear{};b.gear->items=things(3);CHECK(words(b,"own")=="Your own gear and your lockers stay yours. Things of yours that come along: 3. What that save has instead is put aside.");CHECK(words(b,"both").find("your own besides. Things of yours that come along: 3.")!=std::string::npos&&words(b,"save").find("kept for you: 3. F9")!=std::string::npos);
     b.gear->items=things(1);CHECK(words(b,"save").find("kept for you: 1. F9")!=std::string::npos);}
    fs::remove_all(dir);if(failures)return 1;std::puts("own things tests passed");return 0;}
