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
     CHECK(news("ahead","Anna","").empty()&&news("ahead","Anna","19; <b>").empty()&&news("other","Anna","19").empty()&&newsLine({}).empty());CHECK(!news("moved","","").empty()&&!news("split","","").empty()&&!news("sent","","").empty());}

    // The list: bound to the bytes, newest last, bounded, and a damaged one is refused as a whole.
    const std::string a(64,'a'),b(64,'b');
    {gs::Book k;gs::note(k,a,{1,2});gs::note(k,b,{});gs::note(k,a,{1,2,3});CHECK(k.size()==2&&k.back().hash==a);auto back=gs::book(json::parse(gs::document(k).dump()));
     CHECK(back.size()==2&&gs::find(back,a)&&gs::find(back,a)->done==Orders({1,2,3})&&gs::find(back,b)&&gs::find(back,b)->done.empty()&&!gs::find(back,std::string(64,'c')));
     for(int i=0;i<300;++i){auto h=std::to_string(1000+i);gs::note(k,std::string(60,'0')+h,{1});}CHECK(k.size()==gs::BookLines&&gs::find(k,std::string(60,'0')+"1299")&&!gs::find(k,a));CHECK(gs::document(k).dump().size()<gs::BookBytes);
     gs::Orders all;for(int i=0;i<96;++i)all.push_back(10000+i);gs::Book full;for(int i=0;i<200;++i)gs::note(full,std::string(60,'0')+std::to_string(1000+i),all);CHECK(gs::document(full).dump().size()<gs::BookBytes);CHECK(gs::book(json::parse(gs::document(full).dump())).size()==gs::BookLines);}
    for(const char* bad:{"{}","{\"format\":2,\"saves\":[]}","{\"format\":1,\"saves\":[{\"sha256\":\"x\",\"orders\":[1]}]}","[]"}){bool threw=false;try{gs::book(json::parse(bad));}catch(const std::exception&){threw=true;}CHECK(threw);}
    {bool threw=false;try{gs::book(json::parse("{\"format\":1,\"saves\":[{\"sha256\":\""+a+"\",\"orders\":[3,1]}]}"));}catch(const std::exception&){threw=true;}CHECK(threw);}
    if(failures)return 1;
    std::puts("groupbook oracle passed");return 0;
}
