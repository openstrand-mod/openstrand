// A zipline network across players (ziplines.h), without a game: the reader on a fake construction table (only
// ziplines, by both class pointers; the link lists, a list too long or malformed left unread), the game's rule read
// back (one world, the reach of both, standing only), the repair's pace (two checks running, a few at a time, given up
// after three tries) and the levels of this player's own ziplines said once per level.
#include "ziplines.h"
#include "own_strand.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <limits>
#include <stdexcept>
#include <vector>
using namespace mod::ziplines;
static int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"ziplines oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)
struct Memory {
    std::map<uint64_t,std::vector<unsigned char>> blocks;
    unsigned char* at(uint64_t a,size_t n){
        for(auto& b:blocks)if(a>=b.first&&a+n<=b.first+b.second.size())return b.second.data()+(a-b.first);
        return nullptr;}
    void block(uint64_t a,size_t n){blocks[a].assign(n,0);}
    template<class T> void put(uint64_t a,T v){std::memcpy(at(a,sizeof v),&v,sizeof v);}
    bool read(uint64_t a,void* p,size_t n){auto q=at(a,n);if(!q)return false;std::memcpy(p,q,n);return true;}
    uint64_t next=0x30000000;
    uint64_t take(size_t n){uint64_t a=next;next+=(n+0xff)&~uint64_t(0xff);block(a,n);return a;}
    uint64_t string(const std::string& s){uint64_t a=take(0x10+s.size()+1);put<uint32_t>(a+8,uint32_t(s.size()));std::memcpy(at(a+0x10,s.size()),s.data(),s.size());return a+0x10;}
};
constexpr uint64_t Base=0x140000000,Image=0x8000000,Manager=0x20000000;
static uint64_t recordAt(unsigned i){return Manager+mod::structures::TableEnd-i*mod::structures::Stride;}
struct Spec { unsigned slot; uint8_t type,state,owner; uint32_t creator; const char* online; double x,y; uint16_t world; float reach; std::vector<unsigned> links; uint32_t level=1;
              int32_t count=-1,capacity=-1; bool otherClass=false; };
static uint64_t configFor(Memory& m,float reach){static std::map<float,uint64_t> made;auto f=made.find(reach);if(f!=made.end()&&m.at(f->second,8))return f->second;
    uint64_t c=m.take(0x500);m.put(c+Reach,reach);made[reach]=c;return c;}
static void zipline(Memory& m,const Spec& z){
    uint64_t r=recordAt(z.slot),o=r-0x18,q0=Base+(z.otherClass?0x3000000:RecordClass);
    m.put(r,q0);m.put(r+16,q0+0x10);m.put<uint32_t>(r+0x18,100000+z.slot);m.put(r+0x1c,z.type);m.put(r+0x1e,z.state);
    double p[3]={z.x,z.y,10};std::memcpy(m.at(r+0x28,24),p,24);m.put<uint32_t>(r+0x6c,z.level);
    m.put(o,Base+ObjectClass);m.put(o+WorldWord,z.world);m.put(o+ConfigPointer,configFor(m,z.reach));
    m.put(o+0xb2,z.owner);m.put(o+0xb4,z.creator);m.put(o+0xb8,z.online?m.string(z.online):uint64_t(0));
    const int32_t count=z.count>=0?z.count:int32_t(z.links.size()),capacity=z.capacity>=0?z.capacity:count;
    uint64_t entries=count?m.take(size_t(count)*LinkBytes):0;
    for(size_t i=0;i<z.links.size();++i)m.put(entries+i*LinkBytes,z.links[i]?recordAt(z.links[i]):uint64_t(0));
    m.put(o+Links,count);m.put(o+Links+4,capacity);m.put(o+Links+8,entries);
}
static uint64_t R(unsigned slot){return recordAt(slot);}
static bool has(const std::vector<Pair>& v,unsigned from,unsigned to){return std::find(v.begin(),v.end(),Pair{R(from),R(to)})!=v.end();}
int main(){
    Memory m;
    m.block(Base+mod::game::DSConstructionPointManager::Slot,8);m.put(Base+mod::game::DSConstructionPointManager::Slot,Manager);
    m.block(recordAt(mod::structures::MaxRecords),size_t(mod::structures::MaxRecords)*mod::structures::Stride);
    using mod::own_strand::Net;using mod::own_strand::Player;using mod::own_strand::Game;
    zipline(m,{1,23,2,Net,5,"zAAAAAAAAAAAA",0,0,7,350,{2,6}});             // two other players' ziplines, linked both ways
    zipline(m,{2,23,2,Net,6,"zBBBBBBBBBBBB",200,0,7,350,{1,0},2});         // (a null handle in its list: a zipline gone)
    zipline(m,{3,22,2,Player,1,"zOWNOWNOWNOWN",100,50,7,350,{},2});        // this player's, level 2, linked to nothing yet
    zipline(m,{4,26,2,Net,5,"lLADDERLADDER",10,0,7,350,{}});               // a ladder: not a zipline
    zipline(m,{5,23,2,Net,5,"zOTHERCLASSXX",20,0,7,350,{},1,-1,-1,true});  // a slot of another class
    zipline(m,{6,23,0,Net,5,"zKEPTOUTKEPTO",50,0,7,350,{}});               // kept out of play (state 0), still in Z1's list
    zipline(m,{7,23,2,Net,8,"zWORLDEIGHTXX",0,300,8,350,{}});              // another world
    zipline(m,{8,23,1,Net,9,"zLONGLISTXXXX",-300,0,7,350,{},1,500,400});   // a list that is not the game's shape: unread
    zipline(m,{9,21,2,Game,0,nullptr,0,-150,7,100,{}});                    // the game's own, a shorter reach
    mod::discovery::Sampler s{[&](uint64_t a,void* p,size_t n){return m.read(a,p,n);},Base};

    auto all=read(s,Base,Image);
    CHECK(all.size()==7);
    std::map<unsigned,const Zip*> by;for(auto& z:all)for(unsigned i=1;i<=9;++i)if(z.record==R(i))by[i]=&z;
    CHECK(!by.count(4)&&!by.count(5));
    if(by.count(1)&&by.count(2)&&by.count(3)&&by.count(8)&&by.count(9)){
        CHECK(by[1]->links==std::vector<uint64_t>({R(2),R(6)})&&by[1]->linksRead&&by[1]->world==7&&by[1]->reach==350&&by[1]->online=="zAAAAAAAAAAAA");
        CHECK(by[2]->links==std::vector<uint64_t>({R(1)})&&by[2]->level==2&&by[2]->object==R(2)-0x18);
        CHECK(by[3]->owner==Player&&by[3]->links.empty()&&by[3]->linksRead);
        CHECK(!by[8]->linksRead&&by[8]->links.empty());
        CHECK(by[9]->reach==100&&by[9]->online.empty());}
    CHECK(by.count(6)&&!standing(*by[6]));
    {auto rows=dump(all);CHECK(rows.size()==7);
     CHECK(std::find(rows.begin(),rows.end(),std::string("ZIPLINE zAAAAAAAAAAAA id 100001 owner 2 level 1 state 2 world 7 at 0.0,0.0,10.0 reach 350.0 links: zBBBBBBBBBBBB zKEPTOUTKEPTO\n"))!=rows.end());
     CHECK(std::find(rows.begin(),rows.end(),std::string("ZIPLINE zLONGLISTXXXX id 100008 owner 2 level 1 state 1 world 7 at -300.0,0.0,10.0 reach 350.0 links unread\n"))!=rows.end());}

    // The game's rule read back.
    auto c=check(all);
    CHECK(c.ziplines==7&&c.own==1&&c.others==5);
    CHECK(c.links==2&&c.across==1);                  // Z1-Z2 (two builders), Z1-Z6 (one builder)
    CHECK(c.missing.size()==5);
    CHECK(has(c.missing,1,3)&&has(c.missing,3,1)&&has(c.missing,2,3)&&has(c.missing,3,2)&&has(c.missing,1,8));
    CHECK(!has(c.missing,8,1));                      // its list was not read: nothing is said of it
    CHECK(!has(c.missing,1,9)&&!has(c.missing,9,1)); // 150 m: within one reach, not the other's
    CHECK(!has(c.missing,1,7)&&!has(c.missing,7,1)); // another world
    CHECK(c.ghosts.size()==1&&has(c.ghosts,1,6));
    CHECK(line(c)=="ZIPLINES 7 here (1 this player's, 5 other players'), 2 links (1 between players), 5 missing, 1 to ziplines not standing\n");
    {Zip a,b;a.record=1;b.record=2;a.state=b.state=2;a.reach=b.reach=350;a.linksRead=b.linksRead=true;b.at={349.9,0,0};
     CHECK(check({a,b}).missing.size()==2);b.at={350,0,0};CHECK(check({a,b}).missing.empty());
     a.removing=true;b.at={10,0,0};CHECK(check({a,b}).missing.empty());   // marked for removal: not standing
     a.removing=false;a.state=3;CHECK(check({a,b}).missing.empty());a.state=4;CHECK(check({a,b}).missing.size()==2);
     a.state=5;CHECK(check({a,b}).missing.empty());a.state=2;
     a.at[0]=std::numeric_limits<double>::quiet_NaN();CHECK(check({a,b}).missing.empty());a.at[0]=0;
     a.reach=0;CHECK(check({a,b}).missing.empty());}                       // a reach not believed: left out

    // The repair's pace: found at two checks running, then asked; asked again only after two more; given up after three.
    {Keeper k;auto s1=k.step(all,c);
     CHECK(s1.link.empty()&&s1.unlink.empty());
     CHECK(s1.say.size()==1&&s1.say[0].online=="zOWNOWNOWNOWN"&&s1.say[0].level==2);   // only this player's own zipline
     auto s2=k.step(all,c);
     CHECK(s2.link.size()==5&&s2.unlink.size()==1&&s2.unlink[0]==(Pair{R(1),R(6)})&&s2.say.empty());
     auto s3=k.step(all,c);CHECK(s3.link.empty()&&s3.unlink.empty());
     auto s4=k.step(all,c);CHECK(s4.link.size()==5);
     k.step(all,c);auto s6=k.step(all,c);CHECK(s6.link.size()==5&&s6.givenUp.empty());
     k.step(all,c);auto s8=k.step(all,c);CHECK(s8.link.empty()&&s8.givenUp.size()==6);
     auto s9=k.step(all,c);CHECK(s9.link.empty()&&s9.givenUp.empty());   // said once
     // Repaired (no longer found): forgotten, so found again it is tried afresh.
     Check none;none.ziplines=c.ziplines;k.step(all,none);
     k.step(all,c);CHECK(k.step(all,c).link.size()==5);
     // A level rise is said again, the same level not.
     auto more=all;for(auto& z:more)if(z.record==R(3))z.level=3;
     auto lv=k.step(more,none);CHECK(lv.say.size()==1&&lv.say[0].level==3);CHECK(k.step(more,none).say.empty());}
    {auto bad=all;for(auto& z:bad)z.level=1000;Keeper k;CHECK(k.step(bad,{}).say.empty());}
    // At most RepairsPerStep in one step.
    {Check many;for(uint64_t i=1;i<=20;++i)many.missing.push_back({0x1000*i,0x1000*i+0x18});
     Keeper k;k.step({},many);auto s2=k.step({},many);CHECK(s2.link.size()==RepairsPerStep);
     auto s3=k.step({},many);CHECK(s3.link.size()==RepairsPerStep);}   // the ones not asked yet come next
    // A repair as the game would make it reaches the rule: nothing missing or linked to what does not stand.
    {auto net=all;Keeper k;
     auto apply=[&](const Step& st){
        for(auto& p:st.link)for(auto& z:net)if(z.record==p.from)z.links.push_back(p.to);
        for(auto& p:st.unlink)for(auto& z:net)if(z.record==p.from)z.links.erase(std::remove(z.links.begin(),z.links.end(),p.to),z.links.end());};
     for(int i=0;i<3;++i)apply(k.step(net,check(net)));
     auto after=check(net);CHECK(after.missing.empty()&&after.ghosts.empty()&&after.links==4&&after.across==4);}
    // Not on Linux: no game to call.
    {bool threw=false;try{nativeApi(s);}catch(const std::exception&){threw=true;}CHECK(threw);}
    if(failures){std::fprintf(stderr,"ziplines: %d failures\n",failures);return 1;}
    std::puts("ziplines: reader, the game's rule, repair pace and levels pass");
    return 0;
}
