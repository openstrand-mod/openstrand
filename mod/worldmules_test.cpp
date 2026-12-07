// The world's camp MULEs under the authority and puppets scheme (worldmules.h): the keys, which MULEs a game follows, what it
// wakes when it stops, and three games without a game (the table, the relay's STEER and the sleeping of each copy): each MULE
// of a camp is run by the game of the Sam that engages it, the others' copies sleep, a lone game wakes everything.
#include "worldmules.h"
#include "enemyanim.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include "../common/test_support.h"
using namespace mod::worldmules;
namespace au=mod::authority;namespace ts=mod::trapsteer;namespace bc=ds::broadcast;namespace en=mod::enemies;
namespace {
std::array<uint8_t,16> uuidOf(uint64_t n){std::array<uint8_t,16> u{};for(size_t i=0;i<16;++i)u[i]=uint8_t((n*0x9e3779b97f4a7c15ULL>>(i%8*8))^(i*37+n));return u;}
en::Mule muleAt(uint64_t n,double x,double y,double z=0,uint32_t lod=2){en::Mule m;m.address=0x10000+n*0x1000;m.id=uint32_t(n);m.uuid=uuidOf(n);m.state=1;m.lod=lod;m.position={x,y,z};return m;}

void keys(){
    std::set<uint64_t> seen;
    for(uint64_t n=1;n<=5000;++n){const auto k=worldKey(uuidOf(n));
        CHECK(isWorld(k)&&!ts::isTrapKey(k)&&k<=bc::SteerKeyMax&&k<=mod::enemyanim::KeyMax&&(k&au::EpochMask)==0&&(k>>48)==4);
        seen.insert(k);}
    CHECK(seen.size()==5000);                                      // no two of 5000 MULEs share a key
    CHECK(worldKey(uuidOf(7))==worldKey(uuidOf(7)));
    auto u=uuidOf(7);u[15]^=1;CHECK(worldKey(u)!=worldKey(uuidOf(7)));   // every byte of the UUID counts
    const auto k=worldKey(uuidOf(9));
    for(unsigned e:{0u,1u,127u,255u}){const auto w=au::withEpoch(k,uint8_t(e));
        CHECK(au::bare(w)==k&&au::epochOf(w)==e&&isWorld(w)&&!ts::isTrapKey(w)&&w<=bc::SteerKeyMax);
        bc::SteerPose p;p.key=w;p.position={1,2,3};CHECK(bc::detail::steerPoseValid(p));
        mod::enemyanim::Sample s;s.key=w;s.at={1,2,3};s.records=1;
        const auto bytes=mod::enemyanim::encode({s});const auto back=mod::enemyanim::decode(bytes.data(),bytes.size());
        CHECK(back&&back->size()==1&&(*back)[0].key==w);}
    CHECK(!isWorld(ts::memberKey(5,2,1))&&!isWorld(77)&&!isWorld(0));
    CHECK(groupOf({10,10,0})!=0&&groupOf({10,10,0})==groupOf({100,100,5})&&groupOf({10,10,0})!=groupOf({200,10,0}));
}
void selecting(){
    const std::optional<Vec3> porter=Vec3{0,0,0};const std::optional<double> near=100.0;
    std::vector<en::Mule> ms{muleAt(1,10,0),muleAt(2,100,0),muleAt(3,115,0),muleAt(4,20,0,0,0),muleAt(5,30,0)};
    ms[4].rides=true;
    auto p=select(ms,porter,{},true,near);
    CHECK(p.size()==2&&p[0].index==0&&p[1].index==1);            // 10 m and 100 m; 115 m beyond TrackM; no body; a rider
    // Followed already: kept to KeepM, not taken there.
    ms[2].position={135,0,0};ms.push_back(muleAt(6,135,0));
    CHECK(select(ms,porter,{},true,near).size()==2);
    CHECK(select(ms,porter,{worldKey(ms[5].uuid)},true,near).size()==3);
    ms[5].position={141,0,0};CHECK(select(ms,porter,{worldKey(ms[5].uuid)},true,near).size()==2);
    // Removed, or not standing in the list: left alone; a fallen one with a body is followed.
    ms[0].state=5;CHECK(select(ms,porter,{},true,near).size()==1);
    ms[0].state=4;ms[0].flags=uint32_t(en::Fainted)<<19;CHECK(select(ms,porter,{},true,near).size()==2);
    // Alone, or the nearest other player beyond 250 m, or the option off, or no porter: nothing.
    CHECK(select(ms,porter,{},true,std::nullopt).empty()&&select(ms,porter,{},true,251.0).empty()&&!select(ms,porter,{},true,250.0).empty());
    CHECK(select(ms,porter,{},true,270.0).empty()&&!select(ms,porter,{worldKey(ms[1].uuid)},true,270.0).empty()&&select(ms,porter,{worldKey(ms[1].uuid)},true,281.0).empty());   // followed already: the edge is 280 m
    CHECK(select(ms,porter,{},false,near).empty()&&select(ms,std::nullopt,{},true,near).empty());
    // At most 24, the nearest first, the key breaking a tie; the same twice.
    std::vector<en::Mule> many;for(uint64_t n=1;n<=40;++n)many.push_back(muleAt(n,double(n),0));
    auto q=select(many,porter,{},true,near);CHECK(q.size()==MembersMax);
    for(size_t i=1;i<q.size();++i)CHECK(q[i-1].metres<=q[i].metres);
    CHECK(q.back().metres==24&&select(many,porter,{},true,near).size()==q.size()&&select(many,porter,{},true,near)[3].key==q[3].key);
    // The mod's clones (a trap's members, enemies::Mule::clone) are run by their trap's authority: never followed here,
    // whether near this porter or said near it by another game.
    { std::vector<en::Mule> cs{muleAt(1,10,0),muleAt(2,20,0)};cs[0].clone=true;
      auto c=select(cs,porter,{},true,near);CHECK(c.size()==1&&c[0].index==1);
      Heard h;h.key=worldKey(cs[0].uuid);h.player=2;h.epoch=1;h.at={5,0,0};
      CHECK(select(cs,porter,{},true,near,{h},1).size()==1); }
    std::vector<en::Mule> ties{muleAt(1,10,0),muleAt(2,-10,0),muleAt(3,0,10)};auto t=select(ties,porter,{},true,near);
    for(size_t i=1;i<t.size();++i)CHECK(t[i-1].key<t[i].key);
    // Two MULEs with one key: neither.
    std::vector<en::Mule> twins{muleAt(1,10,0),muleAt(2,12,0)};twins[1].uuid=twins[0].uuid;CHECK(select(twins,porter,{},true,near).empty());
}
void releasing(){
    const auto a=muleAt(1,0,0),b=muleAt(2,5,0),c=muleAt(3,9,0);
    auto kept=[](const en::Mule& m,bool slept){Kept k;k.key=worldKey(m.uuid);k.address=m.address;k.id=m.id;k.uuid=m.uuid;k.slept=slept;return k;};
    std::vector<en::Mule> look{a,b,c};
    // a is still followed (kept), b slept and no longer followed (woken), c not slept (forgotten).
    auto r=release({kept(a,true),kept(b,true),kept(c,false)},{worldKey(a.uuid)},look,true,false);
    CHECK(r.wake==std::vector<uint64_t>{worldKey(b.uuid)}&&r.forget==std::vector<uint64_t>{worldKey(c.uuid)}&&r.keep.empty());
    // Everything stops (the option off, alone): every slept one is woken, including a.
    r=release({kept(a,true),kept(b,true),kept(c,false)},{worldKey(a.uuid),worldKey(b.uuid)},look,true,true);
    CHECK(r.wake.size()==2&&r.forget.size()==1);
    // An actor that is not in the look as the same one (freed, replaced, another id): nothing is called on it.
    auto moved=b;moved.address+=0x1000;auto renamed=c;renamed.id+=1;
    r=release({kept(b,true),kept(c,true)},{},{moved,renamed},true,false);CHECK(r.wake.empty()&&r.forget.size()==2);
    r=release({kept(b,true)},{},{},true,false);CHECK(r.wake.empty()&&r.forget.size()==1);   // not listed any more
    // The list could not be read: the slept one is kept to try again, never forgotten.
    r=release({kept(b,true),kept(c,false)},{},{},false,false);CHECK(r.keep==std::vector<uint64_t>{worldKey(b.uuid)}&&r.wake.empty()&&r.forget==std::vector<uint64_t>{worldKey(c.uuid)});
}

// ---- Three games without a game --------------------------------------------------------------------------------------
struct Game {
    uint64_t id=0;Vec3 porter{};bool connected=true,on=true;std::vector<en::Mule> mules;   // its own copies of the camp's MULEs
    au::Table table;ts::Owner owner;ts::Mirror mirror;std::map<uint64_t,Kept> kept;uint64_t sentAt=0;
    uint64_t wakes=0,sleeps=0;
    bool asleep(uint64_t n) const {auto it=kept.find(worldKey(uuidOf(n)));return it!=kept.end()&&it->second.slept;}
    bool mine(uint64_t n) const {return table.mine(worldKey(uuidOf(n)),id);}
    size_t held() const {size_t k=0;for(const auto& [key,e]:table.entries())if(e.player==id)++k;return k;}
};
struct World {
    std::vector<Game> g;uint64_t now=10000;std::vector<bc::SteerNews> wire;
    explicit World(size_t n){g.resize(n);for(size_t i=0;i<n;++i)g[i].id=i+1;}
    void step(){
        now+=200;
        std::vector<bc::SteerNews> out;
        for(auto& x:g){
            std::vector<au::Sam> sams;for(auto& o:g)if(o.connected)sams.push_back({o.id,o.porter,true});
            std::optional<double> otherM;for(auto& o:g)if(o.connected&&&o!=&x){const double d=std::hypot(o.porter[0]-x.porter[0],o.porter[1]-x.porter[1]);if(!otherM||d<*otherM)otherM=d;}
            std::set<uint64_t> tracked;for(const auto& [k,e]:x.table.entries())tracked.insert(k);
            const bool on=x.on&&x.connected;
            const auto picks=select(x.mules,x.porter,tracked,on,otherM);
            std::set<uint64_t> now_;std::vector<ts::Member> mine;
            for(const auto& p:picks){now_.insert(p.key);x.table.track(p.key,0,now,p.group);}
            x.table.keep(now_);
            for(const auto& p:picks){const auto& m=x.mules[p.index];
                std::optional<au::Vec3> place;
                if(x.table.mine(p.key,x.id))place=m.position;
                else if(const auto w=x.mirror.where(p.key,now))place=w->at;
                else place=m.position;
                x.table.decide(p.key,place,sams,x.id,now);x.mirror.member(p.key,x.table.of(p.key));
                const uint64_t holder=x.table.of(p.key);
                Kept k;k.key=p.key;k.address=m.address;k.id=m.id;k.uuid=m.uuid;
                auto it=x.kept.find(p.key);if(it!=x.kept.end())k.slept=it->second.slept;
                if(holder==x.id||holder==0){if(k.slept){k.slept=false;++x.wakes;}}      // its own, or nobody's: awake and native
                else if(!k.slept){k.slept=true;++x.sleeps;}                           // another game's: asleep, a puppet
                x.kept[p.key]=k;
                if(holder==x.id){ts::Member s;s.key=au::withEpoch(p.key,x.table.find(p.key)->epoch);s.at=m.position;mine.push_back(s);}}
            // What stopped being followed.
            std::vector<Kept> all;for(const auto& [k,v]:x.kept)all.push_back(v);
            const auto r=release(all,now_,x.mules,true,false);
            for(auto key:r.wake){++x.wakes;x.kept.erase(key);}
            for(auto key:r.forget)x.kept.erase(key);
            if(now>=x.sentAt+bc::SteerEveryMs&&!mine.empty()){x.sentAt=now;bc::SteerNews n;n.source=x.id;n.groups=x.owner.say(mine,now);if(!n.groups.empty())out.push_back(n);}}
        for(auto& n:out)for(auto& y:g)if(y.id!=n.source&&y.connected){
            const auto t=ts::trapPart(n,[&](uint64_t k){return y.table.find(au::bare(k))!=nullptr;});
            if(t.groups.empty())continue;
            for(const auto& gr:t.groups)for(const auto& p:gr.poses)y.table.heard(au::bare(p.key),n.source,au::epochOf(p.key),now);
            for(const auto& gr:t.groups)for(const auto& p:gr.poses)y.mirror.member(au::bare(p.key),y.table.of(au::bare(p.key)));
            y.mirror.heard(t,now);}
    }
    void run(unsigned seconds){for(unsigned i=0;i<seconds*5;++i)step();}
};
void camp(){
    World w(3);
    // A camp of six MULEs near x = 30 in every game's own world; Ann stands west of it, Bob east, Dee far away.
    w.g[0].porter={0,0,0};w.g[1].porter={60,0,0};w.g[2].porter={2000,0,0};
    for(auto& x:w.g)for(uint64_t n=1;n<=6;++n)x.mules.push_back(muleAt(n,28+double(n),double(n)*2-6));
    w.run(10);
    size_t annHolds=w.g[0].held(),bobHolds=w.g[1].held();
    CHECK(annHolds>=1&&bobHolds>=1&&annHolds+bobHolds==6);          // the spread: the MULEs of one camp split over the two Sams
    for(uint64_t n=1;n<=6;++n){
        CHECK(w.g[0].mine(n)!=w.g[1].mine(n));                        // exactly one of the two runs it
        CHECK(w.g[0].asleep(n)==!w.g[0].mine(n)&&w.g[1].asleep(n)==!w.g[1].mine(n));   // the other's copy sleeps, its own is awake
        CHECK(w.g[0].table.of(worldKey(uuidOf(n)))==w.g[1].table.of(worldKey(uuidOf(n))));   // both agree who
        CHECK(!w.g[2].asleep(n));}
    CHECK(w.g[2].kept.empty()&&w.g[2].table.entries().empty()&&w.g[2].sleeps==0);   // Dee, far away: every MULE native, nothing followed
    // Ann is at 0 m, Bob at 60 m: MULEs nearer Ann (6..) are Ann's in the main; nobody is held by a Sam beyond EngageM.
    // A hand-over: Bob walks next to the camp's west end and Ann leaves for the east: the MULEs go to the nearer Sam.
    w.g[0].porter={200,0,0};w.g[1].porter={20,0,0};
    w.run(15);
    for(uint64_t n=1;n<=6;++n)CHECK(w.g[1].mine(n)&&w.g[0].asleep(n)==false);   // Ann is 170 m off: not followed, awake and native
    CHECK(w.g[0].kept.empty());
    CHECK(w.g[0].wakes>0);                                              // she woke what she had slept
    // Ann comes back: nothing is slept again for a MULE Bob holds and she is not nearer.
    w.g[0].porter={80,0,0};w.run(10);
    for(uint64_t n=1;n<=6;++n)CHECK(w.g[1].table.of(worldKey(uuidOf(n)))==2&&w.g[0].table.of(worldKey(uuidOf(n)))==2&&w.g[0].asleep(n));
}
void alone(){
    World w(2);w.g[0].porter={0,0,0};w.g[1].porter={50,0,0};
    for(auto& x:w.g)for(uint64_t n=1;n<=4;++n)x.mules.push_back(muleAt(n,20+double(n),0));
    w.run(8);
    size_t slept=0;for(uint64_t n=1;n<=4;++n)slept+=w.g[0].asleep(n)+w.g[1].asleep(n);
    CHECK(slept==4);                                                    // each MULE asleep in exactly one of the two games
    // Bob disconnects: Ann is alone, every MULE is native and awake in her game.
    w.g[1].connected=false;w.run(2);
    for(uint64_t n=1;n<=4;++n)CHECK(!w.g[0].asleep(n));
    CHECK(w.g[0].kept.empty()&&w.g[0].table.entries().empty());
    // The option off in a game that follows: all awake at once.
    World v(2);v.g[0].porter={0,0,0};v.g[1].porter={50,0,0};
    for(auto& x:v.g)for(uint64_t n=1;n<=4;++n)x.mules.push_back(muleAt(n,20+double(n),0));
    v.run(8);v.g[0].on=false;v.g[1].on=false;v.run(2);
    for(uint64_t n=1;n<=4;++n)CHECK(!v.g[0].asleep(n)&&!v.g[1].asleep(n));
    CHECK(v.g[0].kept.empty()&&v.g[1].kept.empty());
    // A MULE that leaves the range (walks 200 m off) is woken where it slept, not left asleep.
    World u(2);u.g[0].porter={0,0,0};u.g[1].porter={50,0,0};
    for(auto& x:u.g)for(uint64_t n=1;n<=4;++n)x.mules.push_back(muleAt(n,20+double(n),0));
    u.run(8);
    for(uint64_t n=1;n<=4;++n){u.g[0].mules[n-1].position={400,0,0};u.g[1].mules[n-1].position={400,0,0};}
    u.run(3);
    for(uint64_t n=1;n<=4;++n)CHECK(!u.g[0].asleep(n)&&!u.g[1].asleep(n));
    // A player hits MULE 1 from afar: the Sam that hit it (threat) takes it over its nearer rival.
    World h(2);h.g[0].porter={0,0,0};h.g[1].porter={60,0,0};
    for(auto& x:h.g)x.mules.push_back(muleAt(1,28,0));
    h.run(6);const auto k=worldKey(uuidOf(1));const uint64_t first=h.g[0].table.of(k);CHECK(first==1);
    for(auto& x:h.g)x.table.threat(k,2,3,h.now);
    h.run(4);CHECK(h.g[0].table.of(k)==2&&h.g[1].table.of(k)==2&&h.g[0].asleep(1)&&!h.g[1].asleep(1));
}
}
// A player whose state goes stale for seconds still counts at his last place for GraceMs; one who left, or a relay that went, does not.
void presence(){
    Presence p;
    p.look({{2,{50,0,0},true},{3,{10,0,0},true}},true,1000);
    CHECK(p.present(1000).size()==2);
    p.look({{2,{0,0,0},false},{3,{10,0,0},true}},true,5000);   // 2: connected 0, shown 0, standing still
    auto v=p.present(5000);CHECK(v.size()==2&&v[0].id==2&&v[0].at[0]==50);        // still counted, at his last place
    p.look({{2,{0,0,0},false},{3,{10,0,0},true}},true,1000+GraceMs);CHECK(p.present(1000+GraceMs).size()==2);
    p.look({{2,{0,0,0},false},{3,{10,0,0},true}},true,1000+GraceMs+1);v=p.present(1000+GraceMs+1);CHECK(v.size()==1&&v[0].id==3);   // 12 s without any sign: gone
    p.look({{2,{60,0,0},true}},true,20000);CHECK(p.present(20000).size()==1&&p.present(20000)[0].at[0]==60);   // back (3 left the roster: gone at once)
    p.look({{2,{60,0,0},true}},false,20100);CHECK(p.present(20100).empty());      // the relay is offline: nobody
    p.look({{4,{1,1,1},false}},true,21000);CHECK(p.present(21000).empty());       // heard of, never confirmed
}
// The poses heard of MULEs not followed yet: kept 5 s, 64 at most, and followed when said near this porter whatever their own copy does.
void remote(){
    Remote r;const Vec3 at{30,0,0};
    for(uint64_t n=1;n<=70;++n)r.note(worldKey(uuidOf(n)),2,1,at,1000+n);
    CHECK(r.size()==HeardMax&&r.fresh(1100).size()==HeardMax);
    bool had1=false;for(auto& h:r.fresh(1100))had1=had1||h.key==worldKey(uuidOf(1));CHECK(!had1);   // the oldest went
    CHECK(r.fresh(1070+HeardMs).size()>0&&r.fresh(1070+HeardMs+1).empty());
    r.clear();r.note(worldKey(uuidOf(5)),2,3,{40,0,0},1000);
    std::vector<en::Mule> ms{muleAt(5,200,0,0,0),muleAt(6,10,0)};   // 5: its copy here is 200 m away with no body
    const std::optional<Vec3> porter=Vec3{0,0,0};const std::optional<double> near=100.0;
    auto p=select(ms,porter,{},true,near,r.fresh(1100),1);
    CHECK(p.size()==2&&p[0].index==1&&p[1].index==0&&p[1].remote&&p[1].player==2&&p[1].epoch==3&&p[1].at[0]==40&&!p[0].remote);
    CHECK(select(ms,porter,{},true,near,r.fresh(1100+HeardMs+1),1).size()==1);        // old: not followed
    CHECK(select(ms,porter,{},true,near,r.fresh(1100),2).size()==1);                  // this game is the authority: its own copy decides
    r.clear();r.note(worldKey(uuidOf(5)),2,3,{150,0,0},1000);CHECK(select(ms,porter,{},true,near,r.fresh(1100),1).size()==1);   // said 150 m off
    CHECK(select(ms,porter,{worldKey(uuidOf(5))},true,near,r.fresh(1100),1).size()==1);   // 150 > KeepM 140
    r.clear();r.note(worldKey(uuidOf(5)),2,3,{135,0,0},1000);CHECK(select(ms,porter,{worldKey(uuidOf(5))},true,near,r.fresh(1100),1).size()==2&&select(ms,porter,{},true,near,r.fresh(1100),1).size()==1);
    ms[0].rides=true;CHECK(select(ms,porter,{},true,near,r.fresh(1100),1).size()==1);
    ms[0].rides=false;ms[0].state=4;ms[0].flags=uint32_t(en::Fainted)<<19;r.clear();r.note(worldKey(uuidOf(5)),2,3,{40,0,0},1000);
    CHECK(select(ms,porter,{},true,near,r.fresh(1100),1).size()==1);                  // down here: left alone
}
// A copy with no realized body here is followed for its authority's place but never claimed or said.
void bodies(){CHECK(!mod::worldmules::canRun(0)&&mod::worldmules::canRun(0x1234500));}
void herd(){
    // The fake world's MULEs: listed as readMules lists them, put elsewhere, put to sleep and woken (a repeat changes nothing).
    Herd h;h.set(5,{0,0,0});h.set(6,{1,1,1},false);
    auto m=h.mules();CHECK(m.size()==2&&en::key(m[0].uuid)==5&&m[0].lod==2&&m[0].address==0x10000+5*0x1000&&en::condition(m[0].state,m[0].flags)==en::Up);
    CHECK(en::condition(m[1].state,m[1].flags)!=en::Up);
    CHECK(h.teleport(5,{9,9,9})&&*h.at(5)==(Vec3{9,9,9})&&!h.teleport(7,{0,0,0})&&!h.at(7)&&h.teleports==1);
    CHECK(h.sleep(5,true)&&h.asleep(5)&&!h.sleep(5,true)&&h.sleep(5,false)&&!h.asleep(5)&&h.sleeps==1&&h.wakes==1&&!h.sleep(7,true));
}
int main(){herd();bodies();presence();remote();keys();selecting();releasing();camp();alone();if(failures)return 1;std::puts("world MULEs: the fake herd, their keys, the MULEs a game follows, what it wakes when it stops, three games running a camp's MULEs one each");}
