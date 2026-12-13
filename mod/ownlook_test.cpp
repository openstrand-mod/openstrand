// A player keeps their own look (ownlook.h): the pure rules (plan, refresh, learn, file), the checked writes on a fake inventory, the
// watch's timing, and the keeper's whole story in fake worlds: an own start, a start from another player's save, the host's save
// every start, a locker's change, a preview, a field the game keeps setting back, an accessory the save does not list.
#include "ownlook.h"
#include "looks.h"
#include "../common/test_support.h"
#include <map>
#include <string>
#include <vector>
using namespace mod::ownlook;
namespace {
constexpr uint64_t At=0x1000;   // the inventory component in the fake memory
constexpr unsigned GlassesA=0,GlassesB=1,Cap=2,Santa=3,Headcrab=4,Hair=5,Cyphead=6;
constexpr uint8_t Equipment=0x08;   // an accessory entry that is not a cosmetic
struct Entry {uint8_t type;bool worn;};
// The fake inventory of one Sam: the outfit bytes and the accessory list, laid out as the game's.
struct Sam {
    testsup::FlatMemory m{0x1000,0x6000};
    unsigned writes=0;bool stubborn[Fields]={};uint8_t stubbornValue[Fields]={};bool denyWrites=false;
    Sam(){clear();}
    void clear(){std::fill(m.bytes.begin()+AccessoryList,m.bytes.begin()+AccessoryList+AccessoryCount*AccessoryStride,0);}
    void outfit(uint8_t a,uint8_t b,uint8_t fa,uint8_t fb,uint8_t cap,uint8_t suit){const uint8_t v[6]={a,b,fa,fb,cap,suit};m.put_bytes(At+mod::looks::InventoryOutfit,v,6);}
    void entries(std::vector<Entry> list){
        clear();unsigned i=0;
        for(auto e:list){m.put<uint8_t>(At+AccessoryList+i*AccessoryStride,e.type);m.put<uint8_t>(At+AccessoryList+i*AccessoryStride+AccessoryWorn,e.worn?1:0);++i;}
    }
    void wear(unsigned type,bool on){   // the player's own change (a locker): every entry of that type
        for(unsigned i=0;i<AccessoryCount;++i)if(m.get<uint8_t>(At+AccessoryList+i*AccessoryStride)==TypeId[type])m.put<uint8_t>(At+AccessoryList+i*AccessoryStride+AccessoryWorn,on?1:0);}
    void byte(unsigned i,uint8_t v){m.put<uint8_t>(At+mod::looks::InventoryOutfit+i,v);}
    uint8_t byteAt(unsigned i){return m.get<uint8_t>(At+mod::looks::InventoryOutfit+i);}
    bool worn(unsigned type){for(unsigned i=0;i<AccessoryCount;++i)if(m.get<uint8_t>(At+AccessoryList+i*AccessoryStride)==TypeId[type])return m.get<uint8_t>(At+AccessoryList+i*AccessoryStride+AccessoryWorn)!=0;return false;}
    Inventory inv(){
        Inventory v;v.at=At;v.read=m.reader();
        v.write=[this](uint64_t a,const void* p,size_t n){
            if(denyWrites)return false;
            ++writes;m.put_bytes(a,p,n);
            for(unsigned f=0;f<Bytes;++f)if(stubborn[f]&&a==At+mod::looks::InventoryOutfit+f)m.put<uint8_t>(a,stubbornValue[f]);   // the game sets it back
            return true;};
        return v;
    }
    Look look(){Look l;Entries e;Inventory v=inv();CHECK(readLook(v,l,&e));return l;}
};
std::vector<Entry> all(bool glassesA,bool glassesB,bool cap,bool santa=false){
    return {{0x0d,glassesA},{0x0e,glassesB},{0x0f,cap},{0x24,santa},{0x31,false},{0x32,false},{0x35,false},{Equipment,true}};
}
bool has(const std::vector<std::string>& rows,const char* part){for(auto& r:rows)if(r.find(part)!=std::string::npos)return true;return false;}
unsigned count(const std::vector<std::string>& rows,const char* part){unsigned n=0;for(auto& r:rows)if(r.find(part)!=std::string::npos)++n;return n;}
// One player's file, shared by the sessions of that player.
struct Disk {std::string text;unsigned saves=0;Store store(){Store s;s.load=[this]{return text;};s.save=[this](const std::string& t){text=t;++saves;};return s;}};
// A game run: a fake Sam, a keeper, a clock of 100 ms ticks.
struct Run {
    Sam& sam;std::vector<std::string> rows;Keeper keeper;uint64_t now=1000,world;bool busy=false;
    Run(Sam& s,bool fromOther,Disk& disk,uint64_t w=0x50):sam(s),keeper(fromOther,disk.store(),[this](const std::string& r){rows.push_back(r);}),world(w){}
    void play(uint64_t ms){auto inv=sam.inv();for(uint64_t t=0;t<ms;t+=100){now+=100;keeper.tick(now,world,&inv,busy);}}
};
void rules(){
    CHECK(typeIndex(0x0d)==0&&typeIndex(0x0f)==2&&typeIndex(0x35)==6&&typeIndex(0x33)<0&&typeIndex(0x34)<0&&typeIndex(Equipment)<0);
    CHECK(byteOk(0,63)&&!byteOk(0,64)&&byteOk(4,24)&&!byteOk(4,25)&&byteOk(5,16)&&!byteOk(5,17)&&!byteOk(0,0xff)&&!byteOk(6,0));
    // a Look: bytes, and accessories 1 worn / 0 not / 0xff no entry
    Sam host;host.outfit(1,2,3,4,5,6);host.entries(all(true,false,false));
    Look h=host.look();CHECK(h.valid&&field(h,0)==1&&field(h,5)==6&&field(h,Bytes+GlassesA)==1&&field(h,Bytes+GlassesB)==0&&field(h,Bytes+Cap)==0);
    Sam none;none.outfit(1,2,3,4,5,6);none.entries({{0x0d,true}});Look n=none.look();CHECK(field(n,Bytes+Cap)==0xff&&field(n,Bytes+Santa)==0xff);
    // the plan: bytes that differ and are in range; accessories with an entry; take-offs before put-ons; missing never forced
    Sam mineSam;mineSam.outfit(9,8,7,6,20,10);mineSam.entries(all(false,true,true,true));Look mine=mineSam.look();
    Plan p=makePlan(mine,h,0);
    CHECK(p.n==6+4);   // 6 bytes differ; glasses A off, glasses B on, cap on, Santa on (headcrab etc. equal)
    unsigned lastOff=0,firstOn=99;for(unsigned i=0;i<p.n;++i){if(p.w[i].field<Bytes)continue;if(p.w[i].value==0)lastOff=i;else firstOn=std::min(firstOn,i);}
    CHECK(lastOff<firstOn&&p.w[lastOff].field==Bytes+GlassesA);
    {Sam a;a.outfit(1,2,3,4,5,6);a.entries(all(true,false,false));Sam b;b.outfit(1,2,3,4,5,6);b.entries(all(false,false,true));   // glasses A on in hers, the cap on in the world
     Plan o=makePlan(a.look(),b.look(),0);CHECK(o.n==2&&o.w[0].field==Bytes+Cap&&o.w[0].value==0&&o.w[1].field==Bytes+GlassesA&&o.w[1].value==1);}   // the cap comes off first (its index is higher)
    CHECK(makePlan(mine,h,1u<<4).n==p.n-1&&makePlan(mine,h,0).missing==0);
    Look partial=mine;partial.known=1u<<4;{Plan q=makePlan(partial,h,0);CHECK(q.n==1&&q.w[0].field==4&&q.w[0].value==20);}   // an unknown field is left alone
    Look shortList=h;shortList.have&=uint16_t(~(1u<<Santa));Plan m=makePlan(mine,shortList,0);   // the save does not list the Santa hat
    CHECK(m.missing==1u<<(Bytes+Santa));for(unsigned i=0;i<m.n;++i)CHECK(m.w[i].field!=Bytes+Santa);
    Look bad=mine;bad.b[0]=0xff;bad.b[4]=200;Plan r=makePlan(bad,h,0);for(unsigned i=0;i<r.n;++i)CHECK(r.w[i].field!=0&&r.w[i].field!=4);   // out of range: never written
    CHECK(makePlan(Look{},h,0).n==0&&makePlan(mine,Look{},0).n==0&&makePlan(mine,mine,0).n==0);
    // refresh: the first look is taken whole; a change is taken; an accessory with no entry here stays remembered; hold
    Look snap;uint32_t hold=0;Look at;
    CHECK(refresh(snap,mine,hold,at)==AllFields&&snap.valid&&same(snap,mine));
    CHECK(refresh(snap,mine,hold,at)==0);
    Look noEntry=mine;noEntry.have&=uint16_t(~(1u<<Santa));noEntry.worn&=uint16_t(~(1u<<Santa));
    CHECK(refresh(snap,noEntry,hold,at)==0&&field(snap,Bytes+Santa)==1);
    Look changed=mine;changed.b[4]=3;CHECK(refresh(snap,changed,hold,at)==1u<<4&&snap.b[4]==3);
    {uint32_t held=1u<<4;Look done=h;   // the restore could not bring the cap colour back: the world still shows the other player's
     Look s2=mine;held=1u<<4;refresh(s2,h,held,done);CHECK(s2.b[4]==20&&(held&(1u<<4)));            // held: still the other's value
     Look own=h;own.b[4]=11;refresh(s2,own,held,done);CHECK(s2.b[4]==11&&!(held&(1u<<4)));}       // the player changed it: taken and released
    // learn: only what changed from the baseline becomes the player's
    {Look learnt;CHECK(learn(learnt,h,h)==0&&!learnt.valid);Look now=h;now.b[4]=3;now.worn|=uint16_t(1u<<Santa);now.have|=uint16_t(1u<<Santa);
     CHECK(learn(learnt,now,h)==((1u<<4)|(1u<<(Bytes+Santa)))&&learnt.valid&&learnt.b[4]==3&&learnt.known==((1u<<4)|(1u<<(Bytes+Santa)))&&field(learnt,Bytes+Santa)==1);
     CHECK(learn(learnt,now,h)==0);}
    // the file and the words
    CHECK(decode(encode(mine))&&same(*decode(encode(mine)),mine)&&decode(encode(mine))->known==AllFields);
    Look p2=mine;p2.known=1u<<4|1u<<Bytes;CHECK(decode(encode(p2))->known==p2.known);
    CHECK(!decode("")&&!decode("ownlook v1 1 2 3")&&!decode("ownlook v1 1 2 3 4 5 6 200 0 8191")&&!decode("ownlook v1 1 2 3 4 5 6 0 1 8191")&&!decode("ownlook v1 300 2 3 4 5 6 0 0 8191")&&!decode("ownlook v1 1 2 3 4 5 6 0 0 0"));
    CHECK(describe(mine).find("cap colour 20")!=std::string::npos&&describe(Look{})=="none"&&describe(p).find("on")!=std::string::npos&&describeMask(0)=="none");
    CHECK(fileName(76561)=="own-look-76561.txt"&&fileName(76561)!=fileName(76562));
}
void gate(){
    const uint64_t I=0x7000;
    CHECK(writable(I,I+0x4bdc,1)&&writable(I,I+0x4be1,1)&&!writable(I,I+0x4be2,1)&&!writable(I,I+0x4bdb,1));
    CHECK(writable(I,I+AccessoryList+AccessoryWorn,1)&&writable(I,I+AccessoryList+63*AccessoryStride+AccessoryWorn,1));
    CHECK(!writable(I,I+AccessoryList,1)&&!writable(I,I+AccessoryList+AccessoryWorn+1,1)&&!writable(I,I+AccessoryList+64*AccessoryStride+AccessoryWorn,1));   // a type byte, a next entry's field, past the list
    CHECK(!writable(I,I+0x4bdc,2)&&!writable(I,I+0x4bdc,0)&&!writable(0,0x4bdc,1)&&!writable(I,I-1,1)&&!writable(I,I+0x54c8,1));
}
void writes(){
    Sam s;s.outfit(1,2,3,4,5,6);s.entries(all(true,false,false));
    Sam mineSam;mineSam.outfit(9,8,7,6,20,10);mineSam.entries(all(false,true,true));Look mine=mineSam.look();
    auto inv=s.inv();Look cur;Entries e;CHECK(readLook(inv,cur,&e));Plan plan=makePlan(mine,cur,0);
    RewriteCap caps[Fields];std::vector<std::string> said;
    CHECK(writePlan(plan,inv,e,caps,1000,[&](const std::string& r){said.push_back(r);})==plan.n);
    CHECK(same(s.look(),mine)&&s.byteAt(4)==20&&!s.worn(GlassesA)&&s.worn(GlassesB)&&s.worn(Cap)&&s.worn(Santa)==false);
    CHECK(s.m.get<uint8_t>(At+AccessoryList+7*AccessoryStride+AccessoryWorn)==1);   // the equipment entry is never touched
    // the entry list moved under us: the type is read again before a flag is written
    {Sam t;t.outfit(1,2,3,4,5,6);t.entries(all(true,false,false));auto iv=t.inv();Look c;Entries en;readLook(iv,c,&en);Plan pl=makePlan(mine,c,0);
     t.m.put<uint8_t>(At+AccessoryList,Equipment);   // entry 0 (glasses A) is now equipment
     RewriteCap cp[Fields];unsigned w=writePlan(pl,iv,en,cp,1000,nullptr);CHECK(w<pl.n&&t.m.get<uint8_t>(At+AccessoryList+AccessoryWorn)==1);}
    // a write that does not read back, or is refused, is not counted
    {Sam t;t.outfit(1,2,3,4,5,6);t.entries(all(true,false,false));t.stubborn[4]=true;t.stubbornValue[4]=5;auto iv=t.inv();Look c;Entries en;readLook(iv,c,&en);Plan pl=makePlan(mine,c,0);
     RewriteCap cp[Fields];CHECK(writePlan(pl,iv,en,cp,1000,nullptr)==pl.n-1);
     Sam d;d.outfit(1,2,3,4,5,6);d.entries(all(true,false,false));d.denyWrites=true;auto iv2=d.inv();readLook(iv2,c,&en);RewriteCap cp2[Fields];CHECK(writePlan(pl,iv2,en,cp2,1000,nullptr)==0);}
    // a field the game keeps setting back is written 5 times in 10 s, then left alone (said once)
    {Sam t;t.outfit(1,2,3,4,5,6);t.entries(all(true,false,false));auto iv=t.inv();Look c;Entries en;readLook(iv,c,&en);Plan pl=makePlan(mine,c,0);
     RewriteCap cp[Fields];std::vector<std::string> told;unsigned total=0;
     for(unsigned i=0;i<8;++i){total+=writePlan(pl,iv,en,cp,1000+i*100,[&](const std::string& r){told.push_back(r);});}
     CHECK(t.writes<=pl.n*5+1&&count(told,"more than 5 times")>=1);
     RewriteCap fresh;CHECK(fresh.allow(0)&&fresh.allow(1)&&fresh.allow(2)&&fresh.allow(3)&&fresh.allow(4)&&!fresh.allow(5)&&!fresh.allow(20000));
     RewriteCap spaced;for(unsigned i=0;i<20;++i)CHECK(spaced.allow(i*11000));}
}
void watch(){
    Watch w;
    CHECK(w.step(0,false,0)==Act::None&&w.step(5,false,1000)==Act::None&&w.step(5,false,3999)==Act::None);   // 3 s to settle
    CHECK(w.step(5,false,4000)==Act::Restore&&w.round==1&&w.step(5,false,4100)==Act::None);
    CHECK(w.step(5,false,5500)==Act::Verify&&w.round==2&&w.step(5,false,7000)==Act::Verify&&w.round==3);
    w.done(7000);CHECK(w.steady(5)&&!w.steady(6)&&w.step(5,false,8999)==Act::None&&w.step(5,false,9000)==Act::Snapshot&&w.step(5,false,10000)==Act::None&&w.step(5,false,11000)==Act::Snapshot);
    CHECK(w.step(6,false,12000)==Act::None&&!w.steady(6)&&w.phase==Watch::Phase::Waiting);   // a new world starts again
    CHECK(w.step(6,false,15000)==Act::Restore);
    Watch b;b.step(5,false,0);CHECK(b.step(5,true,5000)==Act::None&&b.step(5,false,5000)==Act::Restore);   // a menu or an event: nothing while it is on
    Watch l;l.step(5,false,0);l.step(0,false,2000);CHECK(l.step(5,false,3500)==Act::None&&l.step(5,false,6400)==Act::None&&l.step(5,false,6500)==Act::Restore);   // gone and back: settles again
}
void ownStart(){
    // A start from the player's own save: the look is remembered (held for 2 s), nothing is ever written
    Sam sam;sam.outfit(9,8,7,6,20,10);sam.entries(all(false,true,true,true));Disk disk;Run r(sam,false,disk);
    r.play(20000);
    CHECK(sam.writes==0&&r.keeper.mine().valid&&same(r.keeper.mine(),sam.look())&&disk.saves==1&&decode(disk.text)&&same(*decode(disk.text),sam.look())&&r.keeper.counters().restores==0);
    // a change at a locker is remembered once it has held; a preview that comes and goes is not
    for(unsigned shift=0;shift<2000;shift+=500){r.play(shift);for(unsigned cycle=0;cycle<5;++cycle){sam.byte(4,3);r.play(1000);sam.byte(4,20);r.play(3000);}}   // a preview that comes and goes: never two reads in a row
    CHECK(r.keeper.mine().b[4]==20&&disk.saves==1);
    sam.byte(4,11);sam.wear(Santa,false);r.play(6000);CHECK(r.keeper.mine().b[4]==11&&field(r.keeper.mine(),Bytes+Santa)==0&&disk.saves==2&&sam.writes==0);
    // an own save whose look is not the remembered one (changed elsewhere, or a stale file): the world's look wins, nothing is written over it
    {Sam other;other.outfit(2,2,2,2,2,2);other.entries(all(true,false,false,false));Disk old;old.text=encode(r.keeper.mine());Run x(other,false,old);x.play(20000);
     CHECK(other.writes==0&&same(x.keeper.mine(),other.look())&&x.keeper.counters().restores==0);}
    // the next session remembers it
    Sam later;later.outfit(1,1,1,1,1,1);later.entries(all(false,false,false));Run again(later,false,disk);CHECK(same(again.keeper.mine(),r.keeper.mine())&&has(again.rows,"remembered look"));
}
void otherStart(){
    // The host's save is loaded: another player's look. After the settle, the remembered look goes back, once, and is read back.
    Sam own;own.outfit(9,8,7,6,20,10);own.entries(all(false,true,true,true));Disk disk;disk.text=encode(own.look());
    Sam sam;sam.outfit(1,2,3,4,5,6);sam.entries(all(true,false,false,false));Run r(sam,true,disk);
    r.play(2900);CHECK(sam.writes==0);   // not before the world has settled
    r.play(8000);
    CHECK(same(sam.look(),own.look())&&r.keeper.counters().restores==1&&r.keeper.counters().gaveUp==0&&has(r.rows,"your look restored")&&has(r.rows,"your look is back"));
    const unsigned written=sam.writes;r.play(30000);CHECK(sam.writes==written&&disk.saves==0&&same(*decode(disk.text),own.look()));   // once: no more writes, the file untouched
    // a change the player makes now (a locker, Fragile's) becomes the remembered look, and nothing fights it
    sam.byte(5,3);sam.wear(Cap,false);r.play(6000);
    CHECK(r.keeper.mine().b[5]==3&&field(r.keeper.mine(),Bytes+Cap)==0&&disk.saves==1&&sam.writes==written&&sam.byteAt(5)==3);
    // the world is loaded again (the same porter): the restore waits the settle, and finds the look already hers
    // a new world (the host's save again): the look goes back again
    Sam again;again.outfit(1,2,3,4,5,6);again.entries(all(true,false,false,false));Run second(again,true,disk);second.play(10000);
    CHECK(same(again.look(),r.keeper.mine())&&second.keeper.counters().restores==1);
    // the same game, a new world (a reload): restored again, once per world
    sam.outfit(1,2,3,4,5,6);sam.entries(all(true,false,false,false));r.world=0x51;r.play(10000);
    CHECK(same(sam.look(),r.keeper.mine())&&r.keeper.counters().restores==2);
}
void missingItem(){
    // The remembered look wears a Santa hat and glasses B; this save lists no Santa hat: it is not forced, and stays remembered
    Sam own;own.outfit(9,8,7,6,20,10);own.entries(all(false,true,true,true));Disk disk;disk.text=encode(own.look());
    Sam sam;sam.outfit(1,2,3,4,5,6);sam.entries({{0x0d,true},{0x0e,false},{0x0f,false}});Run r(sam,true,disk);r.play(10000);
    CHECK(sam.worn(GlassesB)&&sam.worn(Cap)&&!sam.worn(GlassesA)&&sam.byteAt(4)==20&&has(r.rows,"not in this save's accessory list: Santa hat")&&count(sam.look().have==0?r.rows:r.rows,"Santa hat")>=1);
    r.play(20000);CHECK(field(r.keeper.mine(),Bytes+Santa)==1&&disk.saves==0);   // still remembered
    Look w=sam.look();CHECK(field(w,Bytes+Santa)==0xff);
}
void stubborn(){
    // The game puts the cap colour back after every write: three rounds, then the field is held, never fought
    Sam own;own.outfit(9,8,7,6,20,10);own.entries(all(false,true,true,true));Disk disk;disk.text=encode(own.look());
    Sam sam;sam.outfit(1,2,3,4,5,6);sam.entries(all(true,false,false,false));sam.stubborn[4]=true;sam.stubbornValue[4]=5;Run r(sam,true,disk);
    r.play(12000);
    CHECK(r.keeper.counters().gaveUp==1&&has(r.rows,"NOT restored")&&sam.byteAt(4)==5&&r.keeper.mine().b[4]==20&&disk.saves==0);
    const unsigned written=sam.writes;r.play(20000);CHECK(sam.writes==written&&r.keeper.mine().b[4]==20);   // held: the world still shows the other player's
    sam.stubborn[4]=false;sam.byte(4,12);r.play(6000);CHECK(r.keeper.mine().b[4]==12&&disk.saves==1);   // the player changes it: taken
    // every write counted once per round: 3 rounds at most
    CHECK(r.keeper.counters().writes<=3*Fields);
}
void nothingRemembered(){
    // The player's first start is from the host's save: what it shows is not theirs. Nothing is written or remembered until they change something.
    Disk disk;Sam sam;sam.outfit(1,2,3,4,5,6);sam.entries(all(true,false,false,false));Run r(sam,true,disk);r.play(20000);
    CHECK(sam.writes==0&&!r.keeper.mine().valid&&disk.saves==0&&has(r.rows,"no look of yours is remembered yet"));
    sam.byte(4,3);r.play(6000);
    CHECK(r.keeper.mine().valid&&r.keeper.mine().known==1u<<4&&r.keeper.mine().b[4]==3&&disk.saves==1&&sam.writes==0);   // only the field they changed
    // the next start from the host's save: that field goes back, the rest stays the host's
    Sam next;next.outfit(1,2,3,4,5,6);next.entries(all(true,false,false,false));Run n(next,true,disk);n.play(10000);
    CHECK(next.byteAt(4)==3&&next.byteAt(5)==6&&next.worn(GlassesA)&&n.keeper.counters().restores==1);
    // an own start of the same player later takes the whole look
    Sam own;own.outfit(9,8,7,6,3,10);own.entries(all(false,true,true,false));Run o(own,false,disk);o.play(10000);
    CHECK(o.keeper.mine().known==AllFields&&same(o.keeper.mine(),own.look()));
}
void quiet(){
    // A menu or an event: nothing is written or taken while it is on
    Sam own;own.outfit(9,8,7,6,20,10);own.entries(all(false,true,true,true));Disk disk;disk.text=encode(own.look());
    Sam sam;sam.outfit(1,2,3,4,5,6);sam.entries(all(true,false,false,false));Run r(sam,true,disk);r.busy=true;r.play(15000);CHECK(sam.writes==0);
    r.busy=false;r.play(8000);CHECK(same(sam.look(),own.look()));
    // the porter or its inventory not readable: nothing, no crash
    Sam gone;gone.outfit(1,2,3,4,5,6);Disk d2;d2.text=disk.text;Keeper k(true,d2.store(),nullptr);for(unsigned t=0;t<100;++t)k.tick(1000+t*100,0x50,nullptr,false);CHECK(gone.writes==0&&k.phase()==Watch::Phase::Waiting);
    Inventory none;none.at=0;for(unsigned t=0;t<100;++t)k.tick(20000+t*100,0x50,&none,false);CHECK(k.counters().restores==0);
    // an unreadable look: said once, nothing written
    Sam bad;bad.outfit(1,2,3,4,5,6);bad.entries(all(true,false,false,false));Disk d3;d3.text=disk.text;std::vector<std::string> rows;Keeper q(true,d3.store(),[&](const std::string& s){rows.push_back(s);});
    Inventory v=bad.inv();v.read=[](uint64_t,void*,size_t){return false;};for(unsigned t=0;t<150;++t)q.tick(1000+t*100,0x50,&v,false);
    CHECK(bad.writes==0&&count(rows,"was not read")==1);
}
void players(){
    // Two players on one PC keep their own looks, each in their own file
    Disk a,b;Sam sa;sa.outfit(9,8,7,6,20,10);sa.entries(all(false,true,true,true));Run ra(sa,false,a);ra.play(10000);
    Sam sb;sb.outfit(1,1,1,1,1,1);sb.entries(all(true,false,false,false));Run rb(sb,false,b);rb.play(10000);
    CHECK(decode(a.text)&&decode(b.text)&&!same(*decode(a.text),*decode(b.text))&&same(*decode(b.text),sb.look()));
}
}
int main(){
    rules();gate();writes();watch();ownStart();otherStart();missingItem();stubborn();nothingRemembered();quiet();players();
    if(failures)return 1;
    std::puts("ownlook: the player's own look is remembered, put back once from another player's save, never forced and never fought");
    return 0;
}
