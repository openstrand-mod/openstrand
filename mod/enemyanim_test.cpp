// An enemy's animation controls (enemyanim.h): the owner's Gather keeps the nonzero records of every kind and the
// one-frame rises of bools, the payload round-trips (vec3 and vec4 whole, the aim point) and refuses everything
// malformed, the budget keeps whole samples, and the receiver's plan writes each record as the receiver's own type and
// pulses only what a copy would miss.
#include "enemyanim.h"
#include <vector>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
using namespace mod::enemyanim;
namespace {
int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"enemyanim oracle line %d: %s\n",__LINE__,#x);++failures;}}while(0)
constexpr double Pi=3.14159265358979323846;
uint32_t bits(float f){uint32_t u;std::memcpy(&u,&f,4);return u;}
Value val(uint8_t i,Kind k,Raw r){Value v;v.index=i;v.kind=k;v.raw=r;return v;}
Value b1(uint8_t i){return val(i,Kind::Bool,{1,0,0,0});}
Value fl(uint8_t i,float f){return val(i,Kind::Float,{bits(f),0,0,0});}
Value v3(uint8_t i,float x,float y,float z){return val(i,Kind::Vec3,{bits(x),bits(y),bits(z),0});}
Value v4(uint8_t i,float x,float y,float z,float w){return val(i,Kind::Vec4,{bits(x),bits(y),bits(z),bits(w)});}
Sample make(uint64_t key,uint8_t records,std::vector<Value> v,std::vector<uint8_t> rose={}){
    Sample s;s.key=key;s.at={1.25,-2.5,30};s.heading=0.5;s.layout=0xabcdef01;s.records=records;s.values=std::move(v);s.rose=std::move(rose);return s;}
bool near(const Sample& a,const Sample& b){
    for(int i=0;i<3;++i)if(std::fabs(a.at[i]-b.at[i])>0.0051)return false;
    if(a.aim!=b.aim)return false;
    if(a.aim)for(int i=0;i<3;++i)if(std::fabs(a.aimAt[i]-b.aimAt[i])>0.0051)return false;
    return std::fabs(a.heading-b.heading)<1e-4&&a.key==b.key&&a.layout==b.layout&&a.records==b.records&&a.values==b.values&&a.rose==b.rose;}
std::vector<uint8_t> good(){return encode({make(5,10,{b1(1),fl(4,2.5f)},{1,3})});}
bool refused(const std::vector<uint8_t>& b){return !decode(b.data(),b.size()).has_value();}
bool throws(auto f){try{f();}catch(const std::invalid_argument&){return true;}return false;}
Record rec(Kind k,Raw r={}){Record x;x.kind=k;x.raw=r;return x;}
void hash(){
    CHECK(layoutHash({})==2166136261u);
    CHECK(layoutHash({"a"})==((2166136261u^'a')*16777619u^0)*16777619u);
    CHECK(layoutHash({"ab"})!=layoutHash({"a","b"}));
    CHECK(layoutHash({"Move","Speed"})!=layoutHash({"Speed","Move"}));
}
void kinds(){
    CHECK(words(Kind::Bool)==1&&words(Kind::Float)==1&&words(Kind::Vec3)==3&&words(Kind::Vec4)==4);
    CHECK(same(Kind::Bool,{0x101,7,7,7},{1,0,0,0}));                 // a bool by its low byte
    CHECK(!same(Kind::Vec3,{1,2,3,9},{1,2,4,9})&&same(Kind::Vec3,{1,2,3,9},{1,2,3,8}));   // three words count, not the fourth
    CHECK(!same(Kind::Vec4,{1,2,3,4},{1,2,3,5}));
    CHECK(zero(Kind::Bool,{0x100,5,5,5})&&!zero(Kind::Vec3,{0,0,1,0})&&zero(Kind::Vec3,{0,0,0,9}));
}
void roundTrip(){
    Sample a=make(1,135,{b1(0),fl(7,-3.5f),v3(20,1.5f,-2.f,0.25f),v4(30,0,0,0,1.f),fl(134,0.1f)},{0,5});
    a.aim=true;a.aimAt={1145.27,-295.5,148.88};
    a.blocks={{1,{1,2,3}},{4,std::vector<uint8_t>(96,7)}};
    Sample b=make(KeyMax,3,{});b.at={100000,-100000,0};b.heading=Pi;
    Sample c=make(77,0,{});c.at={0.004,-0.006,12.345};c.heading=-Pi;
    Sample d=make(4,255,{b1(254)},{254});d.heading=0;
    auto bytes=encode({a,b,c,d});
    CHECK(!bytes.empty()&&bytes[0]==Version&&bytes[1]==4);
    auto got=decode(bytes.data(),bytes.size());
    CHECK(got&&got->size()==4);
    if(got&&got->size()==4){
        CHECK(near((*got)[0],a));CHECK(near((*got)[1],b));CHECK(near((*got)[2],c));CHECK(near((*got)[3],d));
        CHECK((*got)[0].values[2].raw[2]==bits(0.25f)&&(*got)[0].values[3].raw[3]==bits(1.f));   // vectors whole
        CHECK(std::fabs((*got)[1].heading-Pi)<1e-6&&std::fabs((*got)[2].heading+Pi)<1e-6);
        CHECK(std::fabs((*got)[0].heading-0.5)<1e-4);   // sign and scale
        CHECK(std::fabs((*got)[2].at[1]+0.01)<1e-9);    // centimetres, rounded
        CHECK((*got)[0].aim&&std::fabs((*got)[0].aimAt[2]-148.88)<0.006&&!(*got)[1].aim);
        CHECK((*got)[0].blocks==a.blocks&&(*got)[1].blocks.empty());
        auto again=encode(*got);CHECK(again==bytes);}
    // sizes: 2 + 29 per sample + per value 2 + (1 bool, 4 float, 12 vec3, 16 vec4) + rises + 12 with an aim point
    CHECK(good().size()==2+30+(2+1)+(2+4)+2);
    CHECK(encode({make(3,9,{v3(1,1,2,3),v4(2,1,2,3,4)})}).size()==2+30+14+18);
    Sample w=make(3,4,{b1(1)});w.aim=true;CHECK(encode({w}).size()==2+30+3+12);
    w.blocks={{2,{9,9}}};CHECK(encode({w}).size()==2+30+3+12+4);
}
void budget(){
    Sample big=make(1,255,{});for(int i=0;i<60;++i)big.values.push_back(v4(uint8_t(i),1,1,1,1));   // 2+30+60*18 = 1112: never fits
    Sample mid=make(5,255,{});for(int i=0;i<55;++i)mid.values.push_back(v4(uint8_t(i),1,1,1,1));   // 29+990 = 1019
    Sample small=make(2,4,{b1(1)});                                                              // 32
    auto b=encode({big,small,mid});
    auto got=decode(b.data(),b.size());
    CHECK(got&&got->size()==2&&(*got)[0].key==2&&(*got)[1].key==5);
    CHECK(b.size()<=PayloadMax);
    CHECK(encode({big}).empty());
    auto b2=encode({mid,small},500);auto g2=decode(b2.data(),b2.size());CHECK(g2&&g2->size()==1&&(*g2)[0].key==2);
    CHECK(encode({small},2+33).size()==2+33&&encode({small},2+32).empty());
    std::vector<Sample> many;for(uint64_t k=1;k<=60;++k)many.push_back(make(k,4,{b1(1)}));
    auto m=encode(many);auto gm=decode(m.data(),m.size());CHECK(gm&&gm->size()==(PayloadMax-2)/33);
}
void encodeRefuses(){
    Sample ok=make(5,10,{b1(1),fl(4,2.5f)},{1});CHECK(!throws([&]{encode({ok});}));
    auto bad=[&](auto change){Sample s=ok;change(s);return throws([&]{encode({s});});};
    CHECK(bad([](Sample& s){s.key=0;}));CHECK(bad([](Sample& s){s.key=KeyMax+1;}));
    CHECK(bad([](Sample& s){s.at[0]=NAN;}));CHECK(bad([](Sample& s){s.at[2]=100000.5;}));
    CHECK(bad([](Sample& s){s.aim=true;s.aimAt[1]=INFINITY;}));
    CHECK(bad([](Sample& s){s.heading=3.2;}));CHECK(bad([](Sample& s){s.heading=NAN;}));
    CHECK(bad([](Sample& s){s.values={fl(10,1)};}));
    CHECK(bad([](Sample& s){s.values={fl(4,1),b1(1)};}));            // not increasing
    CHECK(bad([](Sample& s){s.values={fl(1,0)};}));                  // a zero listed
    CHECK(bad([](Sample& s){s.values={val(1,Kind(4),{1,0,0,0})};}));  // no such kind
    CHECK(bad([](Sample& s){s.rose={4};}));                          // a rise of a float
    CHECK(bad([](Sample& s){s.rose={10};}));CHECK(bad([](Sample& s){s.rose={2,2};}));
    CHECK(throws([&]{encode({ok,ok});}));
    CHECK(bad([](Sample& s){s.blocks={{2,{1}},{1,{1}}};}));                     // blocks out of order
    CHECK(bad([](Sample& s){s.blocks={{1,{}}};}));                              // empty
    CHECK(bad([](Sample& s){s.blocks={{1,std::vector<uint8_t>(97,0)}};}));      // too long
    CHECK(bad([](Sample& s){for(uint8_t i=0;i<9;++i)s.blocks.push_back({i,{1}});}));   // too many
    CHECK(throws([&]{Sample s=ok;s.key=0;encode({s},1);}));   // refused even when it would not have fitted
}
void putLe(std::vector<uint8_t>& o,uint64_t v,int n){for(int i=0;i<n;++i)o.push_back(uint8_t(v>>(8*i)));}
std::vector<uint8_t> raw(uint64_t key,uint8_t records,std::vector<std::vector<uint8_t>> values,std::vector<uint8_t> rose,uint8_t aim=0){
    std::vector<uint8_t> o;putLe(o,key,7);putLe(o,100,4);putLe(o,0,4);putLe(o,0,4);putLe(o,0,2);putLe(o,1,4);
    o.push_back(records);o.push_back(uint8_t(values.size()));for(auto& v:values)o.insert(o.end(),v.begin(),v.end());
    o.push_back(uint8_t(rose.size()));for(uint8_t r:rose)o.push_back(r);o.push_back(aim);if(aim==1)putLe(o,0,12);o.push_back(0);return o;}   // no blocks
std::vector<uint8_t> payload(uint8_t ver,uint8_t count,std::vector<std::vector<uint8_t>> s){
    std::vector<uint8_t> o{ver,count};for(auto& x:s)o.insert(o.end(),x.begin(),x.end());return o;}
void decodeRefuses(){
    auto g=good();
    CHECK(!refused(g));
    CHECK(!decode(nullptr,0)&&!decode(nullptr,5));
    CHECK(refused({}));CHECK(refused({Version}));
    for(uint8_t v:{0,1,2,3,5}){auto x=g;x[0]=v;CHECK(refused(x));}
    auto z=g;z[1]=0;CHECK(refused(z));
    auto more=g;more[1]=2;CHECK(refused(more));
    for(size_t n=0;n<g.size();++n)CHECK(refused(std::vector<uint8_t>(g.begin(),g.begin()+n)));
    auto tail=g;tail.push_back(0);CHECK(refused(tail));
    const std::vector<uint8_t> fbool{1,0,1},ffloat{2,1,0,0,0x80,0x3f},fvec3{3,2,0,0,0x80,0x3f,0,0,0,0,0,0,0,0};
    CHECK(!refused(payload(Version,1,{raw(5,10,{fbool,ffloat,fvec3},{1})})));
    CHECK(refused(payload(Version,1,{raw(5,10,{{1,4,1}},{})})));           // kind 4
    CHECK(refused(payload(Version,1,{raw(5,10,{{1,0,0}},{})})));           // a zero bool listed
    CHECK(refused(payload(Version,1,{raw(5,2,{{2,0,1}},{})})));            // index >= records
    CHECK(refused(payload(Version,1,{raw(5,10,{ffloat},{2})})));           // a float rise
    CHECK(refused(payload(Version,1,{raw(5,10,{fvec3,fbool},{})})));       // not increasing
    CHECK(refused(payload(Version,1,{raw(5,10,{},{},2)})));                // aim byte 2
    CHECK(!refused(payload(Version,1,{raw(5,10,{},{},1)})));
    CHECK(refused(payload(Version,1,{raw(0,10,{},{})})));                  // key 0
    CHECK(refused(payload(Version,2,{raw(5,10,{},{}),raw(5,10,{},{})})));  // a key twice
    CHECK(!refused(payload(Version,2,{raw(5,10,{},{}),raw(6,10,{},{})})));
    {auto b=payload(Version,1,{raw(5,10,{},{})});b.back()=1;b.push_back(3);b.push_back(2);b.push_back(7);CHECK(refused(b));b.push_back(8);CHECK(!refused(b));}   // a block short, then whole
    auto cut=payload(Version,1,{raw(5,10,{fvec3},{})});cut.erase(cut.begin()+2+30+4);CHECK(refused(cut));   // a vector short
}
std::vector<Record> frame(std::vector<std::pair<Kind,Raw>> r){std::vector<Record> f;for(auto& [k,v]:r)f.push_back(rec(k,v));return f;}
void gather(){
    Gather g;CHECK(!g.ready());
    auto f0=frame({{Kind::Bool,{0}},{Kind::Float,{0}},{Kind::Vec3,{0,0,0,7}},{Kind::Bool,{0}}});
    g.add(f0);CHECK(g.ready());
    auto s=g.take(7,{1,2,3},0.25,9);CHECK(s.records==4&&s.values.empty()&&s.rose.empty()&&s.key==7&&s.layout==9);
    auto f1=frame({{Kind::Bool,{1}},{Kind::Float,{bits(2)}},{Kind::Vec3,{0,0,bits(1),7}},{Kind::Bool,{0}}});
    g.add(f1);s=g.take(7,{},0,0);
    CHECK(s.rose.size()==1&&s.rose[0]==0);
    CHECK(s.values.size()==3&&s.values[2].kind==Kind::Vec3&&s.values[2].raw[2]==bits(1)&&s.values[2].raw[3]==0);   // the fourth word not sent
    g.add(f1);s=g.take(7,{},0,0);CHECK(s.rose.empty()&&s.values.size()==3);   // held: no new rise
    auto f2=frame({{Kind::Bool,{0}},{Kind::Float,{0}},{Kind::Vec3,{0,0,0,0}},{Kind::Bool,{1}}});
    auto f3=frame({{Kind::Bool,{0}},{Kind::Float,{0}},{Kind::Vec3,{0,0,0,0}},{Kind::Bool,{0}}});
    g.add(f2);g.add(f3);s=g.take(7,{},0,0);
    CHECK(s.rose.size()==1&&s.rose[0]==3&&s.values.empty());   // rose and fell before the take: still a rise
    auto other=f3;other[1].kind=Kind::Bool;g.add(other);g.add(frame({{Kind::Bool,{0}},{Kind::Bool,{1}},{Kind::Vec3,{0}},{Kind::Bool,{0}}}));
    s=g.take(7,{},0,0);CHECK(s.rose.size()==1&&s.rose[0]==1);   // a kind change starts over (no stale rises), then rises again
    Gather h;h.add(frame({{Kind::Bool,{0}},{Kind::Bool,{0}}}));h.add(frame({{Kind::Bool,{1}},{Kind::Bool,{0}},{Kind::Bool,{0}}}));
    s=h.take(1,{},0,0);CHECK(s.rose.empty()&&s.records==3);   // another count: starts over
    h.reset();CHECK(!h.ready());
}
void planning(){
    Sample s=make(1,6,{b1(0),fl(1,2.f),v3(2,1,2,3),v4(5,0,0,0,1)},{3,4});
    std::vector<Record> d={rec(Kind::Bool),rec(Kind::Float),rec(Kind::Vec3),rec(Kind::Bool,{1}),rec(Kind::Float,{bits(9)}),rec(Kind::Vec4)};
    auto ops=plan(s,d,true);
    // sets: 0 bool 1, 1 float 2, 2 vec3, 3 bool 0 (dest 1), 4 float 0 (dest 9), 5 vec4; then pulse 3 (bool, zero in the sample)
    CHECK(ops.size()==7);
    if(ops.size()==7){
        CHECK(ops[0].index==0&&ops[0].op==OpKind::Set&&ops[0].kind==Kind::Bool&&ops[0].raw[0]==1);
        CHECK(ops[1].index==1&&ops[1].kind==Kind::Float&&ops[1].raw[0]==bits(2.f));
        CHECK(ops[2].index==2&&ops[2].kind==Kind::Vec3&&ops[2].raw[2]==bits(3));
        CHECK(ops[3].index==3&&ops[3].kind==Kind::Bool&&ops[3].raw[0]==0);
        CHECK(ops[4].index==4&&ops[4].kind==Kind::Float&&ops[4].raw[0]==0);      // a cleared float as a float
        CHECK(ops[5].index==5&&ops[5].kind==Kind::Vec4&&ops[5].raw[3]==bits(1.f));
        CHECK(ops[6].index==3&&ops[6].op==OpKind::Pulse&&ops[6].kind==Kind::Bool);}
    CHECK(plan(s,d,false).size()==6);   // no pulse when pulses is off (index 4 is a float: never pulsed)
    // equal values: nothing; a vec3 differing only in its last counted word is written
    std::vector<Record> e={rec(Kind::Bool,{1}),rec(Kind::Float,{bits(2.f)}),rec(Kind::Vec3,{bits(1),bits(2),bits(3),99}),rec(Kind::Bool),rec(Kind::Float),rec(Kind::Vec4,{0,0,0,bits(1.f)})};
    CHECK(plan(s,e,false).empty());
    e[2].raw[2]=bits(4);auto o2=plan(s,e,false);CHECK(o2.size()==1&&o2[0].index==2);
    // a listed value of another type than the receiver's record: nothing written there
    auto f=e;f[1].kind=Kind::Bool;f[1].raw={0};CHECK(plan(s,f,false).size()==1);
    // a cleared bool record stays a bool write; a cleared vec4 is a vec4 write
    Sample none=make(1,6,{});auto g=plan(none,{rec(Kind::Bool,{1}),rec(Kind::Float),rec(Kind::Vec3),rec(Kind::Bool),rec(Kind::Float),rec(Kind::Vec4,{0,0,0,5})},false);
    CHECK(g.size()==2&&g[0].kind==Kind::Bool&&g[1].kind==Kind::Vec4&&g[1].raw==Raw{});
    // skip, size mismatch, pulse only when the sample's value is zero and the receiver's record a bool
    std::vector<bool> skip(6,false);skip[1]=true;skip[3]=true;
    auto sk=plan(s,d,true,&skip);bool touched=false;for(auto& o:sk)touched=touched||o.index==1||o.index==3;CHECK(!touched);
    CHECK(plan(s,std::vector<Record>(5),true).empty());
    Sample held=make(1,6,{b1(3)},{3});auto ph=plan(held,{rec(Kind::Bool),rec(Kind::Bool),rec(Kind::Bool),rec(Kind::Bool),rec(Kind::Bool),rec(Kind::Bool)},true);
    CHECK(ph.size()==1&&ph[0].op==OpKind::Set);   // held 1 now: a set, no pulse
}
// A binding kept between ticks is written through only while it still names live parts of the actor's entity.
void binding(){
    constexpr uint64_t Image=0x140000000,Animator=0x3d09910,WeaponVt=0x3dba588,Base=0x10000000;
    std::vector<unsigned char> mem(0x10000);
    auto put=[&](uint64_t a,uint64_t v){std::memcpy(mem.data()+(a-Base),&v,8);};
    auto put32=[&](uint64_t a,uint32_t v){std::memcpy(mem.data()+(a-Base),&v,4);};
    mod::discovery::Sampler s{[&](uint64_t a,void* p,size_t n){if(a<Base||a-Base>mem.size()||n>mem.size()-(a-Base))return false;std::memcpy(p,mem.data()+(a-Base),n);return true;},Image};
    const uint64_t entity=Base+0x100,list=Base+0x200,manager=Base+0x300,weapon=Base+0x400,other=Base+0x500;
    put32(entity+0x90,3);put(entity+0x98,list);put(list,other);put(list+8,manager);put(list+16,weapon);
    put(manager,Image+Animator);put(manager+0x48,entity);put(weapon,Image+WeaponVt);put(other,Image+0x1234);
    const Parts parts{Image+Animator,Image+WeaponVt};
    const Bound kept{Base+0x50,entity,manager,Base+0x600,weapon};
    CHECK(stillBound(s,kept,entity,Base+0x600,parts));
    CHECK(stillBound(s,Bound{kept.actor,entity,manager,0,0},entity,0,parts));            // no AI body, no weapon
    CHECK(!stillBound(s,kept,0,Base+0x600,parts)&&!stillBound(s,kept,entity+0x1000,Base+0x600,parts));   // the actor has another entity now
    CHECK(!stillBound(s,kept,entity,Base+0x700,parts)&&!stillBound(s,kept,entity,0,parts));            // another AI body
    CHECK(!stillBound(s,Bound{0,entity,manager,0,0},entity,0,parts)&&!stillBound(s,Bound{kept.actor,entity,0,0,0},entity,0,parts));
    {auto saved=mem;put(manager,Image+0x4321);CHECK(!stillBound(s,kept,entity,Base+0x600,parts));mem=saved;}    // the manager's memory is something else
    {auto saved=mem;put(manager+0x48,other);CHECK(!stillBound(s,kept,entity,Base+0x600,parts));mem=saved;}    // owned by another entity
    {auto saved=mem;put(list+8,other);CHECK(!stillBound(s,kept,entity,Base+0x600,parts));mem=saved;}           // no longer one of its components
    {auto saved=mem;put(weapon,Image+0x4321);CHECK(!stillBound(s,kept,entity,Base+0x600,parts));mem=saved;}    // the weapon's memory is something else
    {auto saved=mem;put(list+16,other);CHECK(!stillBound(s,kept,entity,Base+0x600,parts));mem=saved;}          // the weapon left the entity
    {auto saved=mem;put32(entity+0x90,9999);CHECK(!stillBound(s,kept,entity,Base+0x600,parts));mem=saved;}
    CHECK(!stillBound(s,Bound{kept.actor,Base+0xfffff0,manager,0,0},Base+0xfffff0,0,parts));                  // unreadable
    // The per-frame check: the same verdicts on the parts' own words, without the component list (a few reads).
    {const uint64_t body=Base+0x600-0x10;put(body,Image+0x5555);Bound q=kept;q.aimHead=Image+0x5555;
     s.reads=0;CHECK(quickBound(s,q,entity,parts));CHECK(s.reads<=6);
     CHECK(quickBound(s,Bound{kept.actor,entity,manager,0,0,0},entity,parts));
     CHECK(!quickBound(s,q,entity+0x1000,parts)&&!quickBound(s,q,0,parts));
     {auto saved=mem;put(manager,Image+0x4321);CHECK(!quickBound(s,q,entity,parts));mem=saved;}
     {auto saved=mem;put(manager+0x48,other);CHECK(!quickBound(s,q,entity,parts));mem=saved;}
     {auto saved=mem;put(weapon,Image+0x4321);CHECK(!quickBound(s,q,entity,parts));mem=saved;}
     {auto saved=mem;put(body,Image+0x6666);CHECK(!quickBound(s,q,entity,parts));mem=saved;}          // the AI body is something else now
     s.reads=0;stillBound(s,kept,entity,Base+0x600,parts);CHECK(s.reads>6);}
    // The full check in the frame: at once when never made, again every FullCheckMs, and when the clock went back.
    CHECK(fullDue(1000,0)&&!fullDue(1000,1000)&&!fullDue(999+FullCheckMs,1000)&&fullDue(1000+FullCheckMs,1000)&&fullDue(900,1000));
    // The frame's age rule: a tick that never ran, one from the future, or an old one allows nothing.
    CHECK(fresh(1000,1000)&&fresh(1000+BindMaxAgeMs,1000)&&!fresh(1001+BindMaxAgeMs,1000)&&!fresh(1000,0)&&!fresh(999,1000));
}
}
int main(){
    hash();kinds();roundTrip();budget();encodeRefuses();decodeRefuses();gather();planning();binding();
    if(failures){std::fprintf(stderr,"enemyanim test: %d failure(s)\n",failures);return 1;}
    std::puts("enemyanim: all checks passed");return 0;
}
