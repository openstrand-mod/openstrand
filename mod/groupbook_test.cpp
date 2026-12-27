// Game-free oracle: a save is noted with exactly the orders it has, or not at all.
#include "groupbook.h"
#include <cstdio>
#include "../common/test_support.h"
using namespace mod::groupbook;
namespace o=mod::orders;
using mod::story::Stamp;
namespace gs=world::groupstory;
static View view(){View v;v.loaded=v.quiet=v.capture=true;v.saveBusy=false;v.orders={{20,o::Progress,2,0},{65,o::Progress,2,1},{10,o::Available,o::Completed,0},{30,o::Progress,2,0}};v.newest=Stamp{"autosave0",1,300};return v;}
static Step at(Recorder& r,View& v,uint64_t t){v.now=t;return r.tick(v);}
static void finish(View& v,uint64_t id){for(auto& x:v.orders)if(x.id==id)x.result=o::Completed;}
// Looks twice a second from `from` up to and including `to`; what came out on the way.
struct Seen {int saves=0;std::vector<Noted> noted;};
static Seen run(Recorder& r,View& v,uint64_t from,uint64_t to){Seen s;for(uint64_t t=from;t<=to;t+=500){auto x=at(r,v,t);s.saves+=x.save;if(x.noted)s.noted.push_back(*x.noted);}return s;}
int main(){
    // Main orders only, ascending. A second "number 14" in the game's table and a side order in the clothes of a main one are not among them.
    {auto v=view();finish(v,65);finish(v,20);v.orders.push_back({0x3d30d9,o::Available,o::Completed,0});CHECK(finished(v.orders)==Orders({10,20}));}
    {auto v=view();v.orders.push_back({40,o::Available,o::Completed,0});CHECK(finished(v.orders)==Orders({10}));v.orders.push_back({50,o::Available,o::Completed,1});CHECK(finished(v.orders)==Orders({10}));}
    CHECK(std::size(gs::Mains)==48&&gs::number(142)==19&&gs::number(165)==0);for(size_t i=1;i<std::size(gs::Mains);++i)CHECK(gs::Mains[i-1].id<gs::Mains[i].id);
    // A save that is there already is not noted, and what a loaded save brings asks for nothing.
    {auto v=view();Recorder r;auto s=run(r,v,0,20000);CHECK(s.saves==0&&s.noted.empty());}
    // The game's own save, no order finished: noted with the orders on show, once, after it has stood still.
    {auto v=view();Recorder r;run(r,v,0,6000);v.saveBusy=true;run(r,v,6500,7500);v.saveBusy=false;v.newest=Stamp{"autosave1",2,400};auto early=run(r,v,8000,9500);CHECK(early.noted.empty());
     auto s=run(r,v,10000,30000);CHECK(s.noted.size()==1&&s.saves==0);if(s.noted.size()==1)CHECK(s.noted[0].file.folder=="autosave1"&&s.noted[0].done==Orders({10}));}
    // An order finished: a save is asked for once it is quiet, then noted with that order; nothing more is asked.
    {auto v=view();Recorder r;run(r,v,0,6000);finish(v,20);auto soon=run(r,v,6500,9000);CHECK(soon.saves==0);auto s=run(r,v,9500,12000);CHECK(s.saves==1);
     v.newest=Stamp{"autosave1",2,400};s=run(r,v,12500,60000);CHECK(s.saves==0&&s.noted.size()==1);if(!s.noted.empty())CHECK(s.noted[0].done==Orders({10,20}));}
    // Nothing is asked for a player who does not offer their story, in a scene, or while the game saves; the saves are noted all the same.
    {auto v=view();v.capture=false;Recorder r;run(r,v,0,6000);finish(v,20);auto s=run(r,v,6500,30000);CHECK(s.saves==0);v.newest=Stamp{"autosave1",2,400};s=run(r,v,30500,40000);CHECK(s.noted.size()==1);}
    {auto v=view();Recorder r;run(r,v,0,6000);finish(v,20);v.quiet=false;CHECK(run(r,v,6500,30000).saves==0);v.quiet=true;v.saveBusy=true;CHECK(run(r,v,30500,40000).saves==0);v.saveBusy=false;CHECK(run(r,v,40500,49000).saves==1);}
    // A side order asks for nothing.
    {auto v=view();Recorder r;run(r,v,0,6000);finish(v,65);CHECK(run(r,v,6500,30000).saves==0);}
    // The game does not save when asked: asked again after two minutes, not at every look.
    {auto v=view();Recorder r;run(r,v,0,6000);finish(v,20);CHECK(run(r,v,6500,120000).saves==1);CHECK(run(r,v,120500,140000).saves==1);}
    // Finished while the game writes: that file is left out, and a new save is asked for.
    {auto v=view();Recorder r;run(r,v,0,6000);v.saveBusy=true;run(r,v,6500,7000);finish(v,20);run(r,v,7500,9000);v.saveBusy=false;v.newest=Stamp{"autosave1",2,400};auto s=run(r,v,9500,30000);CHECK(s.noted.empty()&&s.saves==1);
     v.newest=Stamp{"autosave2",3,500};s=run(r,v,30500,40000);CHECK(s.noted.size()==1);if(!s.noted.empty())CHECK(s.noted[0].file.folder=="autosave2"&&s.noted[0].done==Orders({10,20}));}
    // Finished between the end of the writing and the moment the file shows.
    {auto v=view();Recorder r;run(r,v,0,6000);v.saveBusy=true;run(r,v,6500,7000);v.saveBusy=false;at(r,v,7500);finish(v,20);run(r,v,8000,9000);v.newest=Stamp{"autosave1",2,400};auto s=run(r,v,9500,14000);CHECK(s.noted.empty());}
    // Finished while the file is still settling: it was written before.
    {auto v=view();Recorder r;run(r,v,0,6000);v.newest=Stamp{"autosave1",2,400};at(r,v,6500);finish(v,20);auto s=run(r,v,7000,10000);CHECK(s.noted.empty());}
    // The file changes again while it settles: noted once, as the later one.
    {auto v=view();Recorder r;run(r,v,0,6000);v.newest=Stamp{"autosave1",2,400};run(r,v,6500,7500);v.newest=Stamp{"autosave1",3,420};auto s=run(r,v,8000,20000);CHECK(s.noted.size()==1);if(!s.noted.empty())CHECK(s.noted[0].file.time==3);}
    // One look at a half-read table is no story: neither noted nor taken for a newly finished order afterwards.
    {auto v=view();finish(v,20);Recorder r;run(r,v,0,6000);auto whole=v.orders;v.orders.erase(v.orders.begin());at(r,v,6500);v.orders=whole;auto s=run(r,v,7000,30000);CHECK(s.saves==0);
     v.newest=Stamp{"autosave1",2,400};s=run(r,v,30500,40000);CHECK(s.noted.size()==1);if(!s.noted.empty())CHECK(s.noted[0].done==Orders({10,20}));}
    {auto v=view();auto whole=v.orders;v.orders[2].result=2;Recorder r;at(r,v,0);v.orders=whole;auto s=run(r,v,500,20000);CHECK(s.saves==0);}   // the first look was the half-read one
    // The loading screens of an order do not forget it; a save the game writes meanwhile is left out.
    {auto v=view();Recorder r;run(r,v,0,6000);finish(v,20);run(r,v,6500,7500);v.loaded=false;v.newest=Stamp{"autosave1",2,400};CHECK(run(r,v,8000,20000).noted.empty());v.loaded=true;auto s=run(r,v,20500,40000);CHECK(s.noted.empty()&&s.saves==1);}
    // An older save loaded: nothing to ask for until an order is finished again.
    {auto v=view();finish(v,20);Recorder r;run(r,v,0,6000);v.loaded=false;run(r,v,6500,8000);v.loaded=true;v.orders[0].result=2;CHECK(run(r,v,8500,30000).saves==0);finish(v,20);CHECK(run(r,v,30500,40000).saves==1);}
    // Another folder's older file becomes the newest one (the newest was deleted): not written by this game now.
    {auto v=view();v.newest=Stamp{"autosave3",9,300};Recorder r;run(r,v,0,6000);v.newest=Stamp{"autosave0",1,300};auto s=run(r,v,6500,20000);CHECK(s.noted.empty());}

    // The launcher's news, as the player reads it; a file with anything else in it says nothing.
    {auto news=[](const char* kind,const char* name,const char* orders){auto v=json::Value::object();v.set("format",1);v.set("kind",kind);v.set("name",name);v.set("orders",orders);return newsLine(v);};
     CHECK(news("ahead","Anna","19")=="Anna finished order 19. You can go on from there at your next start.");CHECK(news("ahead","","19, 20 and 22")=="Your group finished orders 19, 20 and 22. You can go on from there at your next start.");
     CHECK(news("ahead","Anna","").empty()&&news("ahead","Anna","19; <b>").empty()&&news("other","Anna","19").empty()&&newsLine({}).empty());CHECK(!news("moved","","").empty()&&!news("split","","").empty()&&!news("sent","","").empty());
     // He plays alone and the server answers again: said with the rest, and by itself when there is no other news.
     auto v=json::Value::object();v.set("format",1);v.set("kind","back");v.set("back",true);CHECK(newsLine(v).find("server is back")!=std::string::npos);
     v.set("kind","sent");const auto both=newsLine(v);CHECK(both.find("can go on from your save. Your group's server is back.")!=std::string::npos);}

    // The list: bound to the bytes, newest last, bounded, and a damaged one is refused as a whole.
    const std::string a(64,'a'),b(64,'b');
    {gs::Book k;gs::note(k,a,{1,2});gs::note(k,b,{});gs::note(k,a,{1,2,3});CHECK(k.size()==2&&k.back().hash==a);auto back=gs::book(json::parse(gs::document(k).dump()));
     CHECK(back.size()==2&&gs::find(back,a)&&gs::find(back,a)->done==Orders({1,2,3})&&gs::find(back,b)&&gs::find(back,b)->done.empty()&&!gs::find(back,std::string(64,'c')));
     for(int i=0;i<300;++i){auto h=std::to_string(1000+i);gs::note(k,std::string(60,'0')+h,{1});}CHECK(k.size()==gs::BookLines&&gs::find(k,std::string(60,'0')+"1299")&&!gs::find(k,a));CHECK(gs::document(k).dump().size()<gs::BookBytes);
     gs::Orders all;for(int i=0;i<96;++i)all.push_back(10000+i);gs::Book full;for(int i=0;i<200;++i)gs::note(full,std::string(60,'0')+std::to_string(1000+i),all);CHECK(gs::document(full).dump().size()<gs::BookBytes);CHECK(gs::book(json::parse(gs::document(full).dump())).size()==gs::BookLines);}
    for(const char* bad:{"{}","{\"format\":2,\"saves\":[]}","{\"format\":1,\"saves\":[{\"sha256\":\"x\",\"orders\":[1]}]}","[]"}){bool threw=false;try{gs::book(json::parse(bad));}catch(const std::exception&){threw=true;}CHECK(threw);}
    {bool threw=false;try{gs::book(json::parse("{\"format\":1,\"saves\":[{\"sha256\":\""+a+"\",\"orders\":[3,1]}]}"));}catch(const std::exception&){threw=true;}CHECK(threw);}
    // Which things a save has: what he had when the game began to write, not what he picked up while the file came.
    {struct Lab{GearKeeper k;GearKeeper::In v;int have=1,begun=0;std::vector<std::pair<std::string,int64_t>> got;
        static int64_t first(const gs::Gear& g){return g.items.items().empty()?0:g.items.items()[0].get("hash").integer();}
        void run(uint64_t to){for(;v.now<=to;v.now+=500){auto o=k.tick(v,[&]{gs::Gear g;auto x=json::Value::object();x.set("hash",have);g.items.push(x);return g;});if(o.begun){++begun;got.push_back({"",first(k.held())});}if(o.settled)got.push_back({o.settled->folder,first(k.held())});}}
        Lab(){v.known=true;v.saveBusy=false;v.newest=Stamp{"autosave0",1,300};}};
     using Got=std::vector<std::pair<std::string,int64_t>>;
     {Lab l;l.run(20000);CHECK(l.got.empty());                                                       // the save that was there says nothing
      l.v.saveBusy=true;l.have=2;l.run(21000);CHECK(l.got==Got({{"",1}}));l.v.saveBusy=false;l.have=3;l.run(24000);l.v.newest=Stamp{"autosave1",2,400};l.run(25000);CHECK(l.got.size()==1);
      l.run(40000);CHECK(l.got==Got({{"",1},{"autosave1",1}}));
      l.v.saveBusy=true;l.run(41000);l.v.newest=Stamp{"autosave2",3,400};l.run(42000);l.v.saveBusy=false;l.run(60000);CHECK(l.got==Got({{"",1},{"autosave1",1},{"",3},{"autosave2",3}}));}   // the next one has what he picked up
     {Lab l;l.run(10000);l.have=2;l.v.newest=Stamp{"autosave1",2,400};l.run(20000);CHECK(l.got==Got({{"",1},{"autosave1",1}}));}   // the writing was too short to be seen
     {Lab l;l.run(10000);l.v.saveBusy=true;l.run(11000);l.v.saveBusy=false;l.v.newest=Stamp{"autosave1",2,400};l.run(12000);l.have=5;l.v.saveBusy=true;l.run(13000);l.v.saveBusy=false;l.v.newest=Stamp{"autosave2",3,400};l.run(30000);
      CHECK(l.got==Got({{"",1},{"",5},{"autosave2",5}}));}                                          // two saves on each other's heels: the later one with its own things
     {Lab l;l.run(10000);l.v.known=false;l.v.newest=Stamp{"autosave1",2,400};l.run(15000);l.v.known=true;l.run(30000);CHECK(l.got.empty());}   // written while nobody could tell: no record
     {Lab l;l.run(10000);l.v.saveBusy=true;l.run(11000);l.v.known=false;l.v.saveBusy=false;l.run(12000);l.v.known=true;l.have=9;l.v.newest=Stamp{"autosave1",2,400};l.run(30000);CHECK(l.got.size()==1);}   // loaded meanwhile: what he has now is another save's
     {Lab l;l.run(10000);l.v.newest=Stamp{"autosave3",0,300};l.run(20000);CHECK(l.got.empty());}   // an older file put back
     {Lab l;l.run(10000);l.v.saveBusy=true;l.run(11000);l.v.saveBusy=false;l.run(30000);l.have=4;l.run(31000);l.v.newest=Stamp{"autosave1",2,400};l.run(40000);CHECK(l.got.back()==std::make_pair(std::string("autosave1"),int64_t(4)));}}   // a save that never came

    // The records and what a start has to settle: read back as written, refused whole when damaged.
    const auto thing=[](int64_t hash){auto x=json::Value::object();x.set("hash",hash);auto l=json::Value::array();l.push(1.0);l.push(0.5);x.set("life",l);return x;};
    {gs::Gears k;for(int i=0;i<20;++i){gs::Gear g;g.hash=std::string(60,'0')+std::to_string(1000+i);g.items.push(thing(i+1));g.apart=i%2;g.of="p-"+std::to_string(i/2);gs::note(k,g);}
     CHECK(k.size()==20);{gs::Gears e;gs::Gear other;other.hash=b;other.of="p-b";gs::note(e,other);for(int i=0;i<100;++i){gs::Gear g;g.hash=std::string(60,'0')+std::to_string(1000+i);g.of="p-a";gs::note(e,g);}CHECK(e.size()==gs::GearPerStory+1&&gs::find(e,b)&&gs::find(e,std::string(60,'0')+"1096")&&!gs::find(e,std::string(60,'0')+"1095"));}
     {gs::Gears e;for(int i=0;i<100;++i){gs::Gear g;g.hash=std::string(60,'0')+std::to_string(1000+i);g.of="p-"+std::to_string(i);gs::note(e,g);}CHECK(e.size()==gs::GearSaves&&!gs::find(e,std::string(60,'0')+"1067")&&gs::find(e,std::string(60,'0')+"1068"));}
     gs::Gear again;again.hash=std::string(60,'0')+"1010";gs::note(k,again);CHECK(k.size()==20&&k.back().hash==again.hash&&k.back().items.items().empty());
     const auto back=gs::gears(json::parse(gs::document(k).dump()));CHECK(back.size()==k.size());for(size_t i=0;i<back.size()&&i<k.size();++i)CHECK(back[i].hash==k[i].hash&&back[i].apart==k[i].apart&&back[i].of==k[i].of&&back[i].items.dump()==k[i].items.dump());
     gs::Gear full;full.hash=a;for(size_t i=0;i<gs::GearItems;++i){auto x=thing(4000000000ll);x.set("where","shelf");x.set("carrier","term-4294967295-19");x.set("amount",12345.5);full.items.push(x);}gs::Gears most;for(int i=0;i<32;++i){full.of="p-"+std::to_string(i);full.hash=std::string(60,'0')+std::to_string(1000+i);gs::note(most,full);}
     CHECK(gs::document(most).dump().size()<gs::GearBytes);const auto now=gs::gearNow(json::parse(gs::gearNow(full).dump()));CHECK(now.items.items().size()==gs::GearItems&&now.apart);full.items.push(thing(1));bool threw=false;try{gs::gearNow(gs::gearNow(full));}catch(const std::exception&){threw=true;}CHECK(threw);}
    // Of the shared cases every save file has its note: another story's stays, one file is noted once, and what is written can be read again.
    {gs::Gears k;const auto say=[&](int i,const char* of,const std::string& file,int n){gs::Gear g;g.hash=std::string(60,'0')+std::to_string(1000+i);g.of=of;g.file=file;for(int j=0;j<n;++j)g.items.push(thing(j+1));gs::noteCases(k,g);};
     const auto has=[&](int i){return gs::find(k,std::string(60,'0')+std::to_string(1000+i))!=nullptr;};
     say(0,"p-b","manualsave1",1);say(1,"p-a","manualsave1",2);for(int i=2;i<40;++i)say(i,"p-a","autosave"+std::to_string(i%3),3);
     CHECK(k.size()==5&&has(0)&&has(1)&&has(37)&&has(38)&&has(39)&&!has(36));                 // the manual save's note outlives a long evening of autosaves
     const auto back=gs::casesList(json::parse(gs::document(k).dump()));CHECK(back.size()==5&&back[1].file=="manualsave1"&&back[1].of=="p-a"&&back[1].items.items().size()==2);
     for(int i=100;i<300;++i)say(i,"p-a","",0);CHECK(k.size()==gs::CasesPerStory+1&&has(0)&&has(299)&&!has(1));
     for(int i=300;i<500;++i)say(i,("p-"+std::to_string(i)).c_str(),"x",0);CHECK(k.size()==gs::CasesSaves&&has(499)&&!has(0));
     gs::Gear full;full.hash=a;full.file="manualsave22";full.of="p-4b9c593d1a9c";for(size_t i=0;i<gs::GearItems;++i){auto x=thing(4294967295ll);x.set("book","18446744073709551615");x.set("id","c1y2p0ijbcs");x.set("slot","18446744073709551615");x.set("x",-12345.67891);x.set("y",-12345.67891);x.set("z",-12345.67891);x.set("area",int64_t(4294967295ll));full.items.push(x);}
     for(int i=0;i<40;++i){full.of="p-"+std::to_string(i);full.hash=std::string(60,'0')+std::to_string(1000+i);gs::noteCases(k,full);}
     CHECK(k.size()==gs::CasesAll/gs::GearItems&&gs::document(k).dump().size()<gs::GearBytes);}
    {gs::Own o;o.of="p-1";CHECK(!o.any()&&!gs::own(gs::document(o)).any()&&gs::own(gs::document(o)).of=="p-1");o.undo={"t1-ab"};CHECK(gs::own(gs::document(o)).undo==o.undo&&gs::own(gs::document(o)).batch.empty());
     o.batch="t2-cd";o.choice="both";o.taken=b;o.apart=false;o.items.push(thing(7));const auto r=gs::own(json::parse(gs::document(o).dump()));CHECK(r.batch==o.batch&&r.choice=="both"&&r.taken==b&&!r.apart&&r.items.items().size()==1&&r.undo==o.undo);
     gs::OwnDone d{{"t1-ab"},"t2-cd"};const auto e=gs::ownDone(json::parse(gs::document(d).dump()));CHECK(e.undo==d.undo&&e.batch==d.batch&&gs::ownDone(gs::document(gs::OwnDone{})).batch.empty());}
    {const auto refused=[](const std::string& t,int what){try{const auto v=json::parse(t);if(what==0)gs::gears(v);else if(what==1)gs::own(v);else gs::ownDone(v);return false;}catch(const std::exception&){return true;}};
     CHECK(refused("{}",0)&&refused("{}",1)&&refused("{}",2)&&refused("{\"format\":1,\"saves\":[{\"sha256\":\"x\",\"items\":[]}]}",0)&&refused("{\"format\":1,\"saves\":[{\"sha256\":\""+a+"\",\"items\":[{\"hash\":0}]}]}",0));
     CHECK(refused("{\"format\":1,\"undo\":[\"A b\"]}",1)&&refused("{\"format\":1,\"undo\":[\"\"]}",2)&&refused("{\"format\":1,\"batch\":\"../x\"}",2)&&refused("{\"format\":1,\"take\":{\"batch\":\"b\",\"choice\":\"mine\",\"taken\":\""+a+"\",\"items\":[]}}",1));}
    if(failures)return 1;
    std::puts("groupbook oracle passed");return 0;
}
