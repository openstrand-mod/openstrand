// Game-free host capture oracle: the first look, unsafe worlds and old checkpoint bytes never imply completion.
#include "storyfinish.h"
#include "../world/storysave_format.h"
#include <cstdio>
using namespace mod::storyfinish;
namespace o=mod::orders;
static unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"hostfinish oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
static Session context(){return {"game1","shared1","server1",true,true,"",{},""};}
static View view(){View v;v.loaded=v.active=v.quiet=true;v.saveBusy=false;v.orders={{10,o::Progress,2,0},{11,o::Progress,2,1},{12,o::Available,o::Completed,0}};v.newest=mod::story::Stamp{"autosave0",1,400};return v;}
static Step at(Host& h,View& v,uint64_t t){v.now=t;return h.tick(v);}
using mod::story::Stamp;
// The first two looks agree, so the baseline is taken (nothing completed yet counts).
static void base(Host& h,View& v){at(h,v,0);at(h,v,1);}
int main(){
    {auto v=view();Host h(context());base(h,v);v.orders[0].result=o::Completed;at(h,v,1000);CHECK(!at(h,v,3000).save);CHECK(at(h,v,4000).save);CHECK(!at(h,v,6000).ready);CHECK(!at(h,v,9000).ready);}
    // The order's own loading screens and a look without orders pause the capture; the completed order is still saved after them.
    {auto v=view();Host h(context());base(h,v);v.orders[0].result=o::Completed;at(h,v,1000);v.loaded=false;CHECK(!at(h,v,2000).clear);v.loaded=true;
     auto orders=v.orders;v.orders.clear();CHECK(!at(h,v,2500).clear);v.orders=orders;CHECK(!at(h,v,3000).save);CHECK(at(h,v,6000).save);}
    {auto v=view();Host h(context());base(h,v);v.loaded=false;at(h,v,1000);v.loaded=true;v.orders[0].result=o::Completed;at(h,v,2000);CHECK(at(h,v,5000).save);}   // completed during the loading itself
    {auto v=view();Host h(context());CHECK(!at(h,v,0).save);CHECK(!at(h,v,1).save);CHECK(!at(h,v,5000).save);v.orders[0].result=o::Completed;v.orders[1].result=o::Completed;
     v.quiet=false;CHECK(!at(h,v,6000).save);CHECK(!at(h,v,10000).save);v.quiet=true;v.saveBusy=true;CHECK(!at(h,v,12000).save);v.saveBusy=false;
     CHECK(!at(h,v,13000).save);CHECK(!at(h,v,15999).save);CHECK(at(h,v,16000).save);CHECK(!at(h,v,19000).ready);
     v.newest=Stamp{"autosave1",2,500};CHECK(!at(h,v,20000).ready);CHECK(!at(h,v,21999).ready);auto s=at(h,v,22000);CHECK(s.ready&&s.ready->covered.orders==std::vector<uint64_t>({10,11}));
     if(s.ready){CHECK(s.ready->file.folder=="autosave1");h.published();CHECK(!at(h,v,26000).save);}
     // One look without a completed order is a half-read table: it neither clears nor forgets; the same absence twice does.
     v.loaded=false;CHECK(!at(h,v,27000).clear);v.loaded=true;v.orders[0].result=2;CHECK(!at(h,v,28000).clear);v.orders[0].result=o::Completed;CHECK(!at(h,v,28200).clear);
     v.orders[0].result=2;CHECK(!at(h,v,28400).clear);CHECK(at(h,v,28800).clear);v.orders[0].result=o::Completed;CHECK(!at(h,v,29000).save);CHECK(!at(h,v,31000).save);CHECK(at(h,v,31800).save);
     v.newest=Stamp{"autosave2",3,600};at(h,v,32000);auto after=at(h,v,34000);CHECK(after.ready&&after.ready->covered.timeline=="game1-1"&&after.ready->covered.sequence==1);}
    {auto v=view();Host h(context());base(h,v);v.orders[0].result=o::Completed;at(h,v,1000);CHECK(at(h,v,4000).save);
     v.orders[1].result=o::Completed;v.newest=Stamp{"autosave1",2,600};at(h,v,5000);auto s=at(h,v,7000);CHECK(s.ready&&s.ready->covered.orders==std::vector<uint64_t>({10}));h.published();CHECK(!at(h,v,8000).save);CHECK(!at(h,v,10000).save);CHECK(at(h,v,11000).save);}
    // A shared story that is not published by this player never saves; an inactive group keeps what finished and saves when it is active.
    for(int disabled=0;disabled<2;++disabled){auto c=context();auto v=view();if(disabled==0)c.shared=false;if(disabled==1)c.publisher=false;Host h(c);base(h,v);v.orders[0].result=o::Completed;CHECK(!at(h,v,1000).save);CHECK(!at(h,v,5000).save);v.active=false;CHECK(!at(h,v,9000).save);}
    {auto v=view();Host h(context());base(h,v);v.active=false;v.orders[0].result=o::Completed;auto first=at(h,v,1000);CHECK(first.pending&&*first.pending==std::vector<uint64_t>({10}));CHECK(!at(h,v,5000).save);CHECK(!at(h,v,9000).save);
     v.active=true;CHECK(!at(h,v,10000).save);CHECK(at(h,v,13000).save);}
    {auto v=view();Host h(context());base(h,v);v.account=false;v.orders[0].result=o::Completed;at(h,v,1000);CHECK(!at(h,v,5000).save);CHECK(!at(h,v,9000).save);v.account=true;CHECK(!at(h,v,10000).save);CHECK(at(h,v,13000).save);}
    // The first looks of a table are not trusted until two agree: a stale first read of an order as unfinished is no completion.
    {auto v=view();Host h(context());v.orders[0].result=2;at(h,v,0);v.orders[0].result=o::Completed;at(h,v,1);at(h,v,2);CHECK(!at(h,v,5000).save);CHECK(!at(h,v,9000).save);}
    // Orders that were completed when the game was last quit and never captured (pendingFrom) are captured after a restart while they still are.
    {auto v=view();v.orders[0].result=o::Completed;Host h(context(),{10,99});auto first=at(h,v,0);CHECK(!first.pending);auto second=at(h,v,1);CHECK(second.pending&&*second.pending==std::vector<uint64_t>({10}));
     CHECK(!at(h,v,3000).save);CHECK(!at(h,v,5000).save);CHECK(at(h,v,6000).save);v.newest=Stamp{"autosave1",2,500};at(h,v,6500);auto r=at(h,v,8500);CHECK(r.ready&&r.ready->covered.orders==std::vector<uint64_t>({10}));}
    {auto v=view();Host h(context(),{11});base(h,v);CHECK(!at(h,v,5000).save);CHECK(!at(h,v,9000).save);}
    // What the earlier launches published stays in the coverage while its orders are completed; a missing one makes another timeline.
    {auto v=view();v.orders[0].result=o::Completed;auto c=context();c.covered={"old","shared1","server1","old-0",3,{10}};Host h(c);base(h,v);v.orders[1].result=o::Completed;at(h,v,1000);CHECK(at(h,v,4000).save);
     v.newest=Stamp{"autosave1",2,500};at(h,v,4500);auto r=at(h,v,6500);CHECK(r.ready&&r.ready->covered.timeline=="old-0"&&r.ready->covered.sequence==4&&r.ready->covered.orders==std::vector<uint64_t>({10,11}));
     CHECK(r.ready&&r.ready->covered.instance=="game1");}
    {auto v=view();auto c=context();c.covered={"old","shared1","server1","old-0",3,{10}};Host h(c);at(h,v,0);auto second=at(h,v,1);CHECK(second.clear);
     v.orders[1].result=o::Completed;at(h,v,1000);CHECK(at(h,v,4000).save);v.newest=Stamp{"autosave1",2,500};at(h,v,4500);auto r=at(h,v,6500);CHECK(r.ready&&r.ready->covered.timeline=="game1-1"&&r.ready->covered.sequence==1&&r.ready->covered.orders==std::vector<uint64_t>({11}));}
    // A save that is not newer than the one at the request never counts, even when its stamp is another.
    {auto v=view();Host h(context());base(h,v);v.orders[0].result=o::Completed;at(h,v,1000);CHECK(at(h,v,4000).save);v.newest=Stamp{"backup0",0,300};at(h,v,5000);CHECK(!at(h,v,8000).ready);v.newest=Stamp{"autosave1",2,500};at(h,v,9000);CHECK(at(h,v,11000).ready.has_value());}
    // The private room: no save request there; a checkpoint written after the completion is the capture, a file that was there already is not.
    {auto v=view();Host h(context());base(h,v);v.orders[0].result=o::Completed;at(h,v,1000);v.quiet=false;v.room=true;bool asked=false;
     for(uint64_t t=2000;t<=4000;t+=500){asked|=at(h,v,t).save;}
     CHECK(!asked);CHECK(!at(h,v,5000).ready);
     v.newest=Stamp{"autosave1",2,500};at(h,v,6000);CHECK(!at(h,v,7999).ready);auto r=at(h,v,8000);CHECK(r.ready&&r.ready->file.folder=="autosave1"&&r.ready->covered.orders==std::vector<uint64_t>({10}));asked|=r.save;CHECK(!asked);
     if(r.ready){h.published();CHECK(!at(h,v,9000).ready);}}
    {auto v=view();Host h(context());base(h,v);v.orders[0].result=o::Completed;at(h,v,1000);v.quiet=false;v.room=false;v.newest=Stamp{"autosave1",2,500};at(h,v,2000);CHECK(!at(h,v,6000).ready);}   // neither quiet nor settled room
    {auto v=view();Host h(context());base(h,v);v.orders[0].result=o::Completed;at(h,v,1000);CHECK(at(h,v,4000).save);v.quiet=false;v.room=true;v.newest=Stamp{"autosave1",2,500};at(h,v,5000);CHECK(at(h,v,7000).ready.has_value());}   // the request's save finishes while the player is in the room
    {mod::ui::State u;u.flagsKnown=true;CHECK(quiet(true,false,false,false,true,u));CHECK(!quiet(false,false,false,false,true,u));CHECK(!quiet(true,true,false,false,true,u));CHECK(!quiet(true,false,true,false,true,u));CHECK(!quiet(true,false,false,true,true,u));CHECK(!quiet(true,false,false,false,false,u));u.flagsKnown=false;CHECK(!quiet(true,false,false,false,true,u));u.flagsKnown=true;
     for(auto n:{0,2,3,6,11,12,18,19,20,22,26,27,28,29,30,41}){u.flags=mod::ui::bit(unsigned(n));CHECK(!quiet(true,false,false,false,true,u));}
     u.flags=mod::ui::bit(31)|mod::ui::bit(31+4);CHECK(quiet(true,false,false,false,true,u));   // night and path recording are not a screen
     u.flags=0;u.next=mod::ui::bit(3);CHECK(!quiet(true,false,false,false,true,u));}
    {mod::ui::State u;u.flagsKnown=true;u.flags=u.next=mod::ui::bit(3);CHECK(room(true,false,false,false,true,u));CHECK(!quiet(true,false,false,false,true,u));
     CHECK(!room(false,false,false,false,true,u));CHECK(!room(true,true,false,false,true,u));CHECK(!room(true,false,true,false,true,u));CHECK(!room(true,false,false,true,true,u));CHECK(!room(true,false,false,false,false,u));
     for(auto n:{0,2,4,5,6,11,12,13,18,19,20,22,26,27,28,29,30,41}){auto w=u;w.flags|=mod::ui::bit(unsigned(n));CHECK(!room(true,false,false,false,true,w));w=u;w.next|=mod::ui::bit(unsigned(n));CHECK(!room(true,false,false,false,true,w));}
     auto w=u;w.next=0;CHECK(!room(true,false,false,false,true,w));w=u;w.flags=0;w.next=0;CHECK(!room(true,false,false,false,true,w));w=u;w.flagsKnown=false;CHECK(!room(true,false,false,false,true,w));}

    {auto c=context();CHECK(session(document(c)).instance==c.instance);Manifest m;m.covered={"game1","shared1","server1","game1-0",1,{10}};m.file={"autosave1",10,200};m.hash=world::storysave::hash("bytes");m.time=100;CHECK(manifest(document(m)).hash==m.hash);
     auto bad=document(m);bad.set("file","../manualsave0");bool refused=false;try{manifest(bad);}catch(...){refused=true;}CHECK(refused);
     auto offer=document(m);offer.set("generation",1);offer.set("next_start",true);c.publisher=false;CHECK(offered(c,offer,0));CHECK(!offered(c,offer,1));
     for(auto key:{"instance","playthrough","server"}){bad=offer;bad.set(key,"other");CHECK(!offered(c,bad,0));}c.shared=false;CHECK(!offered(c,offer,0));}
    // The small files between the launcher and the mod are bound to their playthrough, sha and place in the timeline.
    {auto c=context();c.covered={"old","shared1","server1","old-0",3,{10}};c.why="idle for a reason";auto back=session(document(c));CHECK(back.covered.timeline=="old-0"&&back.covered.sequence==3&&back.covered.orders==std::vector<uint64_t>({10})&&back.why==c.why);
     auto bad=document(c);bad.set("covered","not a coverage");CHECK(session(bad).covered.orders.empty()&&session(bad).instance==c.instance);
     CHECK(pendingFrom(c,world::storyfinish::pendingDocument(c,{10,11}))==std::vector<uint64_t>({10,11}));auto other=c;other.playthrough="another";CHECK(pendingFrom(other,world::storyfinish::pendingDocument(c,{10})).empty());
     other=c;other.server="another";CHECK(pendingFrom(other,world::storyfinish::pendingDocument(c,{10})).empty());
     auto sha=world::storysave::hash("bytes");auto done=world::storyfinish::publishedDocument(c.covered,sha,5);CHECK(publishedMatches(done,c.covered,sha));CHECK(!publishedMatches(done,c.covered,world::storysave::hash("other")));
     auto later=c.covered;later.sequence=4;CHECK(!publishedMatches(done,later,sha));later=c.covered;later.timeline="old-1";CHECK(!publishedMatches(done,later,sha));
     CHECK(announcedFrom(c,world::storyfinish::announcedDocument(c,7))==7);CHECK(announcedFrom(other,world::storyfinish::announcedDocument(c,7))==0);}
    if(failures)return 1;
    std::puts("hostfinish oracle passed");return 0;
}
