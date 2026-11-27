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
// A follower copy's member: walks to the owner's place, its own porter's ring never steers it while the owner is
// heard, put there only beyond SnapM (live 2026-11-27: the member walked off after its own porter until the 12 m rule).
void follower(){
    Mirror m;const auto key=memberKey(Team,Trigger,0);m.owner(trapOf(key),1);
    bc::SteerNews n;n.source=1;bc::SteerGroup g;bc::SteerPose p;p.key=key;p.position={100,200,30};g.poses={p};n.groups={g};
    m.heard(n,5000);
    const Vec3 ring{90,200,30};   // its own porter's follow ring, 10 m the other way
    auto at=[&](double dx){return Vec3{100+dx,200,30};};
    for(double dx:{2.5,5.8,8.9,11.9}){const auto mv=m.plan(key,at(dx),5000);CHECK(mv.what==Do::Walk);
        const auto st=steerOf(mv,m.where(key,5000).has_value(),ring);
        CHECK(st.synced&&st.what==Do::Walk&&st.to[0]==100&&st.to[1]==200);}
    {const auto mv=m.plan(key,at(12.1),5000);CHECK(mv.what==Do::Snap&&mv.to[0]==100);
     const auto st=steerOf(mv,true,ring);CHECK(st.what==Do::Snap&&st.to[0]==100);}
    {const auto mv=m.plan(key,at(1.5),5000);CHECK(mv.what==Do::None);
     const auto st=steerOf(mv,true,ring);CHECK(st.synced&&st.what==Do::None);}   // there: its own ring does not pull it off
    // The owner silent: its own options again, as without a convoy.
    {const auto mv=m.plan(key,at(5),5000+StaleMs+1);const auto st=steerOf(mv,m.where(key,5000+StaleMs+1).has_value(),ring);
     CHECK(!st.synced&&st.what==Do::Walk&&st.to[0]==90);
     CHECK(steerOf(mv,false,std::nullopt).what==Do::None);}
}
// A mirror's walk start goes toward the owner's place: its loop round its own porter's ring is made again round the
// owner's place, and again when the owner's place moves over RecentreM; a loop round it is kept.
void loop(){
    auto ring=[](Vec3 c){std::vector<Vec3> v;for(int k=0;k<4;++k)v.push_back({c[0]+3*std::cos(k*1.5707963),c[1]+3*std::sin(k*1.5707963),c[2]});return v;};
    const Vec3 owner{100,200,30},ownPorter{90,200,30};
    CHECK(remakeLoop({},owner));
    CHECK(remakeLoop(ring(ownPorter),owner));                 // round this game's porter: made again
    CHECK(!remakeLoop(ring(owner),owner));                    // round the owner's place: kept
    CHECK(!remakeLoop(ring(owner),{100+RecentreM-0.5,200,30}));
    CHECK(remakeLoop(ring(owner),{100+RecentreM+0.5,200,30})); // the owner's place moved
}
int main(){three();turns();keys();follower();loop();if(failures)return 1;std::puts("trap members in the same place: three games follow the owner's members, nobody else's");}
