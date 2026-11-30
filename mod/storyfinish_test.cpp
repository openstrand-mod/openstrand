// Game-free host capture oracle: the first look, unsafe worlds and old checkpoint bytes never imply completion.
#include "storyfinish.h"
#include "../world/storysave_format.h"
#include <cstdio>
using namespace mod::storyfinish;
namespace o=mod::orders;
static unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"hostfinish oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
static Session context(){return {"game1","shared1","server1",true,true};}
static View view(){View v;v.loaded=v.active=v.quiet=true;v.saveBusy=false;v.orders={{10,o::Progress,2,0},{11,o::Progress,2,1},{12,o::Available,o::Completed,0}};v.newest=mod::story::Stamp{"autosave0",1,400};return v;}
static Step at(Host& h,View& v,uint64_t t){v.now=t;return h.tick(v);}
int main(){
    {auto v=view();Host h(context());at(h,v,0);v.orders[0].result=o::Completed;at(h,v,1000);CHECK(at(h,v,3000).save);CHECK(!at(h,v,4000).ready);CHECK(!at(h,v,6000).ready);}
    // The order's own loading screens and a look without orders pause the capture; the completed order is still saved after them.
    {auto v=view();Host h(context());at(h,v,0);v.orders[0].result=o::Completed;at(h,v,1000);v.loaded=false;CHECK(!at(h,v,2000).clear);v.loaded=true;
     auto orders=v.orders;v.orders.clear();CHECK(!at(h,v,2500).clear);v.orders=orders;CHECK(!at(h,v,3000).save);CHECK(at(h,v,6000).save);}
    {auto v=view();Host h(context());at(h,v,0);v.loaded=false;at(h,v,1000);v.loaded=true;v.orders[0].result=o::Completed;at(h,v,2000);CHECK(at(h,v,5000).save);}   // completed during the loading itself
    {auto v=view();Host h(context());CHECK(!at(h,v,0).save);CHECK(!at(h,v,5000).save);v.orders[0].result=o::Completed;v.orders[1].result=o::Completed;
     v.quiet=false;CHECK(!at(h,v,6000).save);CHECK(!at(h,v,10000).save);v.quiet=true;v.saveBusy=true;CHECK(!at(h,v,12000).save);v.saveBusy=false;
     CHECK(!at(h,v,13000).save);CHECK(!at(h,v,15999).save);CHECK(at(h,v,16000).save);CHECK(!at(h,v,19000).ready);
     v.newest=mod::story::Stamp{"autosave1",2,500};CHECK(!at(h,v,20000).ready);CHECK(!at(h,v,21999).ready);auto s=at(h,v,22000);CHECK(s.ready&&s.ready->covered.orders==std::vector<uint64_t>({10,11}));
     if(s.ready){CHECK(s.ready->file.folder=="autosave1");h.published();CHECK(!at(h,v,26000).save);}
     v.loaded=false;CHECK(!at(h,v,27000).clear);v.loaded=true;v.orders[0].result=2;CHECK(at(h,v,28000).clear);v.orders[0].result=o::Completed;CHECK(!at(h,v,29000).save);CHECK(at(h,v,31000).save);
     v.newest=mod::story::Stamp{"autosave2",3,600};at(h,v,32000);auto after=at(h,v,34000);CHECK(after.ready&&after.ready->covered.timeline=="game1-1");}
    {auto v=view();Host h(context());at(h,v,0);v.orders[0].result=o::Completed;at(h,v,1000);CHECK(at(h,v,3000).save);
     v.orders[1].result=o::Completed;v.newest=mod::story::Stamp{"autosave1",2,600};at(h,v,4000);auto s=at(h,v,6000);CHECK(s.ready&&s.ready->covered.orders==std::vector<uint64_t>({10}));h.published();CHECK(!at(h,v,7000).save);CHECK(at(h,v,10000).save);}
    for(int disabled=0;disabled<3;++disabled){auto c=context();auto v=view();if(disabled==0)c.shared=false;if(disabled==1)c.publisher=false;if(disabled==2)v.active=false;Host h(c);at(h,v,0);v.orders[0].result=o::Completed;CHECK(!at(h,v,1000).save);CHECK(!at(h,v,5000).save);}
    {mod::ui::State u;u.flagsKnown=true;CHECK(quiet(true,false,false,false,true,u));CHECK(!quiet(false,false,false,false,true,u));CHECK(!quiet(true,true,false,false,true,u));CHECK(!quiet(true,false,true,false,true,u));CHECK(!quiet(true,false,false,true,true,u));CHECK(!quiet(true,false,false,false,false,u));u.flagsKnown=false;CHECK(!quiet(true,false,false,false,true,u));u.flagsKnown=true;
     for(auto n:{0,2,3,6,11,12,18,19,20,22,26,28,29,30,41}){u.flags=mod::ui::bit(unsigned(n));CHECK(!quiet(true,false,false,false,true,u));}}
    {auto c=context();CHECK(session(document(c)).instance==c.instance);Manifest m;m.covered={"game1","shared1","server1","game1-0",1,{10}};m.file={"autosave1",10,200};m.hash=world::storysave::hash("bytes");m.time=100;CHECK(manifest(document(m)).hash==m.hash);
     auto bad=document(m);bad.set("file","../manualsave0");bool refused=false;try{manifest(bad);}catch(...){refused=true;}CHECK(refused);
     auto offer=document(m);offer.set("generation",1);offer.set("next_start",true);c.publisher=false;CHECK(offered(c,offer,0));CHECK(!offered(c,offer,1));
     for(auto key:{"instance","playthrough","server"}){bad=offer;bad.set(key,"other");CHECK(!offered(c,bad,0));}c.shared=false;CHECK(!offered(c,offer,0));}
    if(failures)return 1;
    std::puts("hostfinish oracle passed");return 0;
}
