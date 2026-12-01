// Trap members in the same place (trapsteer.h): three games of a convoy without a game. Ann's game owns the trap and
// says its members; Bob's and Cid's copies walk (and snap when far) to where Ann's are; poses of the trap from a game
// that does not own it move nothing; a member not heard any more is not moved; every member gets its turn on the wire;
// the trap's keys are told apart from the MULEs'; the owner is the trigger player's or the host's.
#include "trapsteer.h"
#include <cmath>
#include <set>
#include <cstdio>
using namespace mod::trapsteer;
namespace {
int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"trapsteer oracle line %d: %s\n",__LINE__,#x);++failures;}}while(0)
struct Game {
    uint64_t id=0;Owner owner;Mirror mirror;std::vector<Member> copies;   // this game's own copies of the trap's members
    bool owns=false;
};
constexpr uint32_t Team=0x123456;constexpr unsigned Trigger=3;
double off(const Game& a,const Game& b,size_t i){return std::hypot(a.copies[i].at[0]-b.copies[i].at[0],a.copies[i].at[1]-b.copies[i].at[1]);}
void three(){
    Game g[3];g[0].id=1;g[1].id=2;g[2].id=3;
    for(auto& x:g){for(unsigned i=0;i<3;++i){Member m;m.key=memberKey(Team,Trigger,i);m.at={100.0+i*5,200,30};x.copies.push_back(m);}
        x.mirror.owner(trapOf(memberKey(Team,Trigger,0)),ownerOf("trigger",1,2));}
    g[0].owns=true;
    // Each game's own AI moves its copies its own way: Ann's run east at 3 m/s, Bob's and Cid's chase their own porters.
    uint64_t now=10000,sentAt=0;std::vector<bc::SteerNews> wire;
    for(int t=0;t<200;++t){now+=100;
        for(auto& m:g[0].copies)m.at[0]+=0.3;
        for(auto& m:g[1].copies)m.at[1]+=0.25;
        for(auto& m:g[2].copies)m.at[1]-=0.25;
        if(now>=sentAt+bc::SteerEveryMs){sentAt=now;   // the relay: each owner's STEER to the others
            for(auto& x:g)if(x.owns){bc::SteerNews n;n.source=x.id;n.groups=x.owner.say(x.copies,now);if(!n.groups.empty())wire.push_back(n);}
            // Cid says the trap's members too (he believes them his): nobody follows him.
            {bc::SteerNews n;n.source=3;n.groups=g[2].owner.say(g[2].copies,now);wire.push_back(n);}
            for(auto& n:wire)for(auto& x:g)if(x.id!=n.source)x.mirror.heard(n,now);
            wire.clear();}
        for(auto& x:g){if(x.owns)continue;
            for(auto& m:x.copies){const auto mv=x.mirror.plan(m.key,m.at,now);
                if(mv.what==Do::Snap)m.at=mv.to;
                else if(mv.what==Do::Walk){const double d=std::hypot(mv.to[0]-m.at[0],mv.to[1]-m.at[1]),step=std::min(d,0.5);
                    for(int k=0;k<2;++k)m.at[size_t(k)]+=(mv.to[size_t(k)]-m.at[size_t(k)])/d*step;}}}}
    for(size_t i=0;i<3;++i){CHECK(off(g[0],g[1],i)<3);CHECK(off(g[0],g[2],i)<3);}
    CHECK(g[1].mirror.dropped>0&&g[2].mirror.dropped==0);   // Cid's poses of Ann's trap dropped by Bob
    CHECK(g[0].copies[0].at[0]>150);                        // Ann's own copies were never moved by anyone
    // Ann stops saying: after StaleMs nothing moves Bob's copies.
    const auto key=memberKey(Team,Trigger,1);
    CHECK(g[1].mirror.plan(key,{0,0,0},now).what==Do::Snap);
    CHECK(g[1].mirror.plan(key,{0,0,0},now+StaleMs+1).what==Do::None&&!g[1].mirror.where(key,now+StaleMs+1));
    // Carried forward by its speed, at most LeadMs.
    {const auto a=g[1].mirror.where(key,now),b=g[1].mirror.where(key,now+300);CHECK(a&&b&&b->at[0]>a->at[0]&&b->at[0]-a->at[0]<1.5);}
}
void turns(){
    Owner o;std::vector<Member> ms;for(unsigned i=0;i<20;++i){Member m;m.key=memberKey(Team,1,i);m.at={10.0+i,10,0};ms.push_back(m);}
    std::set<uint64_t> said;uint64_t now=1000;
    for(int call=0;call<2;++call){now+=400;for(auto& g:o.say(ms,now))for(auto& p:g.poses)said.insert(p.key);}
    CHECK(said.size()==20);                                  // 12, then the other 8 first
    auto g=o.say(ms,now+400);size_t n=0;for(auto& x:g){n+=x.poses.size();for(size_t k=1;k<x.poses.size();++k)CHECK(x.poses[k-1].key<x.poses[k].key);}
    CHECK(n==bc::SteerPosesMax);
    // At most four cells; a member of a fifth waits.
    std::vector<Member> far;for(unsigned i=0;i<5;++i){Member m;m.key=memberKey(Team,1,i);m.at={double(i)*300,0,0};far.push_back(m);}
    Owner p;auto f=p.say(far,1000);CHECK(f.size()==bc::SteerGroupsMax);
    for(size_t k=1;k<f.size();++k)CHECK(f[k-1].x<f[k].x||(f[k-1].x==f[k].x&&f[k-1].y<f[k].y));
    bc::Steer s;s.player=1;s.groups=f;CHECK(bc::detail::steerValid(s));
}
void keys(){
    const auto k=memberKey(0xabcdef,63,255);
    CHECK(isTrapKey(k)&&keyTeam(k)==0xabcdef&&keyTrigger(k)==63&&keyMember(k)==255&&trapOf(k)==memberKey(0xabcdef,63,0)&&k<=bc::SteerKeyMax);
    CHECK(!isTrapKey(12345)&&ownerOf("host",7,9)==9&&ownerOf("trigger",7,9)==7&&ownerOf("",7,9)==7);
    bc::SteerNews n;n.source=4;bc::SteerGroup g;bc::SteerPose a;a.key=77;bc::SteerPose b;b.key=memberKey(1,1,1);g.poses={a,b};n.groups={g};
    CHECK(trapPart(n,true).groups.size()==1&&trapPart(n,true).groups[0].poses[0].key==b.key&&trapPart(n,false).groups[0].poses[0].key==77);
}
}
// A member with its own authority (authority.h): its poses come from that player, with the epoch in the key; the trap
// owner's poses of that member move nothing, the trap's other members still follow the owner.
void authorityMember(){
    Mirror m;const uint64_t k0=memberKey(5,2,0),k1=memberKey(5,2,1);m.owner(trapOf(k0),1);m.member(k1,2);
    auto news=[](uint64_t from,uint64_t key,double x){bc::SteerNews n;n.source=from;bc::SteerGroup g;bc::SteerPose p;p.key=key;p.position={x,0,0};g.poses={p};n.groups={g};return n;};
    m.heard(news(1,k1,10),1000);m.heard(news(2,mod::authority::withEpoch(k1,3),20),1000);m.heard(news(1,k0,30),1000);m.heard(news(2,k0,40),1000);
    CHECK(m.where(k1,1000)&&m.where(k1,1000)->at[0]==20&&m.where(k1,1000)->key==k1);
    CHECK(m.where(k0,1000)&&m.where(k0,1000)->at[0]==30);CHECK(m.dropped==2);
}
// The world's MULEs (worldmules.h): their keys travel in the same STEER, are said by the same Owner and followed from their
// authority only; a tracked one goes with the trap members, an untracked or unknown one stays with the MULEs' own keys.
void worldKeys(){
    const uint64_t k=WorldBit|0x123456789aULL,u=WorldBit|0x55;
    CHECK(isWorldKey(k)&&!isTrapKey(k)&&isWorldKey(mod::authority::withEpoch(k,200))&&!isWorldKey(memberKey(1,1,1))&&!isWorldKey(77)&&!isWorldKey(k|(uint64_t(1)<<49)));
    Owner o;Member m;m.key=mod::authority::withEpoch(k,2);m.at={1,2,3};Member t;t.key=memberKey(1,1,1);t.at={4,5,6};
    uint64_t n=0;for(auto& g:o.say({m,t},1000))for(auto& p:g.poses){++n;CHECK(bc::detail::steerPoseValid(p));}
    CHECK(n==2);
    Mirror mi;mi.member(k,2);
    auto news=[](uint64_t from,uint64_t key,double x){bc::SteerNews s;s.source=from;bc::SteerGroup g;bc::SteerPose p;p.key=key;p.position={x,0,0};g.poses={p};s.groups={g};return s;};
    mi.heard(news(3,mod::authority::withEpoch(k,1),10),1000);mi.heard(news(2,mod::authority::withEpoch(k,1),20),1000);
    CHECK(mi.where(k,1000)&&mi.where(k,1000)->at[0]==20&&mi.dropped==1);
    // Nobody holds it (player 0): nobody's poses are taken.
    mi.member(u,0);mi.heard(news(2,u,5),1000);CHECK(!mi.where(u,1000));
    bc::SteerNews n2;n2.source=4;bc::SteerGroup g;bc::SteerPose a,b,c;a.key=k;b.key=u;c.key=77;g.poses={a,b,c};n2.groups={g};
    auto tracked=[&](uint64_t x){return x==k;};
    const auto in=trapPart(n2,true,tracked),out=trapPart(n2,false,tracked);
    CHECK(in.groups.size()==1&&in.groups[0].poses.size()==1&&in.groups[0].poses[0].key==k);
    CHECK(out.groups.size()==1&&out.groups[0].poses.size()==2&&out.groups[0].poses[0].key==u&&out.groups[0].poses[1].key==77);
    CHECK(trapPart(n2,true).groups.empty()&&trapPart(n2,false).groups[0].poses.size()==3);   // no world option: the old split
}
// The world's BTs (btworld.h): bit 49 keys are said, heard from their authority only and go with the tracked members.
void btKeys(){
    const uint64_t k=BtBit|0x123456789aULL;
    CHECK(isBtKey(k)&&isBtKey(mod::authority::withEpoch(k,9))&&!isBtKey(WorldBit|0x55)&&!isBtKey(memberKey(1,1,1))&&!isBtKey(77)&&!isWorldKey(k)&&!isTrapKey(k));
    Owner o;Member m;m.key=mod::authority::withEpoch(k,3);m.at={1,2,3};
    const auto g=o.say({m},1000);CHECK(g.size()==1&&g[0].poses.size()==1&&mod::authority::bare(g[0].poses[0].key)==k);
    Mirror mi;mi.member(k,2);
    bc::SteerNews s;s.source=3;bc::SteerGroup gr;bc::SteerPose p;p.key=mod::authority::withEpoch(k,1);p.position={10,0,0};gr.poses={p};s.groups={gr};
    mi.heard(s,1000);CHECK(!mi.where(k,1000)&&mi.dropped==1);   // not its authority
    s.source=2;mi.heard(s,1000);CHECK(mi.where(k,1000)&&mi.where(k,1000)->at[0]==10);
    auto tracked=[&](uint64_t x){return mod::authority::bare(x)==k;};
    CHECK(trapPart(s,true,tracked).groups.size()==1&&trapPart(s,false,tracked).groups.empty());
    CHECK(trapPart(s,true).groups.empty()&&trapPart(s,false).groups.size()==1);
}
// One STEER carries the members and the poses of group_enemy_positions: neither waits for the other's turn.
void together(){
    auto pose=[](uint64_t key,double x){bc::SteerPose p;p.key=key;p.position={x,0,0};return p;};
    auto group=[](int32_t x,uint16_t d,std::vector<bc::SteerPose> v){bc::SteerGroup g;g.x=x;g.y=0;g.distance=d;g.poses=std::move(v);return g;};
    const uint64_t a=WorldBit|5,b=WorldBit|9;
    auto o=with({group(1,0,{pose(a,130),pose(b,140)})},{group(0,40,{pose(77,10)}),group(1,90,{pose(3,150)})});
    CHECK(o.size()==2&&o[0].x==0&&o[0].distance==40&&o[1].distance==90&&o[1].poses.size()==3&&o[1].poses[0].key==3&&o[1].poses[2].key==b);
    bc::Steer k;k.player=1;k.sequence=1;k.groups=o;CHECK(bc::detail::steerValid(k));
    // Both halves are read back as if each had been said alone.
    bc::SteerNews n;n.source=2;n.groups=o;auto world=[](uint64_t x){return isWorldKey(x);};
    CHECK(trapPart(n,true,world).groups.size()==1&&trapPart(n,true,world).groups[0].poses.size()==2);
    const auto rest=trapPart(n,false,world);CHECK(rest.groups.size()==2&&rest.groups[0].distance==40&&rest.groups[1].distance==90&&rest.groups[1].poses.size()==1);
    // Never more than a STEER holds; the members stay whole, and a key is said once.
    std::vector<bc::SteerPose> ten,five;for(uint64_t i=0;i<10;++i)ten.push_back(pose(WorldBit|(i+1),i));for(uint64_t i=0;i<5;++i)five.push_back(pose(i+1,i));
    auto f=with({group(0,0,ten)},{group(0,7,five)});CHECK(f.size()==1&&f[0].poses.size()==bc::SteerPosesMax);k.groups=f;CHECK(bc::detail::steerValid(k));
    std::vector<bc::SteerGroup> four;for(int i=0;i<4;++i)four.push_back(group(i,0,{pose(WorldBit|uint64_t(i+1),i)}));
    auto c=with(four,{group(9,5,{pose(50,9)}),group(2,6,{pose(51,9)})});CHECK(c.size()==4&&c[2].poses.size()==2&&c[2].distance==6);k.groups=c;CHECK(bc::detail::steerValid(k));
    auto once=with({group(0,0,{pose(8,1)})},{group(1,0,{pose(8,130)})});CHECK(once.size()==1&&once[0].poses.size()==1);
    CHECK(with({},{group(0,1,{pose(5,1)})}).size()==1&&with({group(0,0,{pose(a,1)})},{}).size()==1);
}
int main(){three();turns();keys();authorityMember();worldKeys();btKeys();together();if(failures)return 1;std::puts("trap members in the same place: three games follow the owner's members, nobody else's");}
