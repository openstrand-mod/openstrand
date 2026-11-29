// An enemy's animation controls (enemyanim.h): the owner's Gather keeps the nonzero records and the one-frame rises, the
// payload round-trips and refuses everything malformed, the budget keeps whole samples, and the receiver's plan writes
// bools as bools and floats as floats and pulses only what a copy would miss.
#include "enemyanim.h"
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
Sample make(uint64_t key,uint8_t records,std::vector<std::pair<uint8_t,uint32_t>> v,std::vector<uint8_t> rose={}){
    Sample s;s.key=key;s.at={1.25,-2.5,30};s.heading=0.5;s.layout=0xabcdef01;s.records=records;s.values=std::move(v);s.rose=std::move(rose);return s;}
bool near(const Sample& a,const Sample& b){
    for(int i=0;i<3;++i)if(std::fabs(a.at[i]-b.at[i])>0.0051)return false;
    if(a.aim!=b.aim)return false;
    if(a.aim)for(int i=0;i<3;++i)if(std::fabs(a.aimAt[i]-b.aimAt[i])>0.0051)return false;
    return std::fabs(a.heading-b.heading)<1e-4&&a.key==b.key&&a.layout==b.layout&&a.records==b.records&&a.values==b.values&&a.rose==b.rose;}
std::vector<uint8_t> good(){return encode({make(5,10,{{1,1},{4,bits(2.5f)}},{2,3})});}
bool refused(std::vector<uint8_t> b){return !decode(b.data(),b.size()).has_value();}
void hash(){
    CHECK(layoutHash({})==2166136261u);
    CHECK(layoutHash({"a"})==((2166136261u^'a')*16777619u^0)*16777619u);
    CHECK(layoutHash({"ab"})!=layoutHash({"a","b"}));
    CHECK(layoutHash({"Move","Speed"})==layoutHash({"Move","Speed"}));
    CHECK(layoutHash({"Move","Speed"})!=layoutHash({"Speed","Move"}));
}
void roundTrip(){
    Sample a=make(1,135,{{0,1},{7,bits(-3.5f)},{134,0xdeadbeef}},{5,9});
    Sample b=make(KeyMax,3,{});b.at={100000,-100000,0};b.heading=Pi;
    Sample c=make(77,0,{});c.at={0.004,-0.006,12.345};c.heading=-Pi;
    Sample d=make(4,255,{{254,2}},{254});d.heading=0;
    a.aim=true;a.aimAt={1145.27,-295.5,148.88};   // a soldier's aim point
    auto bytes=encode({a,b,c,d});
    CHECK(!bytes.empty()&&bytes[0]==Version&&bytes[1]==4);
    auto got=decode(bytes.data(),bytes.size());
    CHECK(got&&got->size()==4);
    if(got&&got->size()==4){
        CHECK(near((*got)[0],a));CHECK(near((*got)[1],b));CHECK(near((*got)[2],c));CHECK(near((*got)[3],d));
        CHECK(std::fabs((*got)[1].heading-Pi)<1e-6&&std::fabs((*got)[2].heading+Pi)<1e-6);
        CHECK(std::fabs((*got)[0].heading-0.5)<1e-4);   // sign and scale
        CHECK(std::fabs((*got)[2].at[0]-0.0)<1e-9&&std::fabs((*got)[2].at[1]+0.01)<1e-9);   // centimetres, rounded
        // a second round trip changes nothing
        auto again=encode(*got);CHECK(again==bytes);}
    // size: 2 + 29+5n+r per sample (+12 with an aim point)
    CHECK(good().size()==2+29+10+2);
    {Sample w=make(3,4,{{1,1}});w.aim=true;w.aimAt={100000,-100000,0.5};auto b=encode({w});CHECK(b.size()==2+29+5+12);
     auto g=decode(b.data(),b.size());CHECK(g&&g->size()==1&&(*g)[0].aim&&std::fabs((*g)[0].aimAt[2]-0.5)<1e-9&&near((*g)[0],w));
     w.aimAt[0]=NAN;bool threw=false;try{encode({w});}catch(const std::invalid_argument&){threw=true;}CHECK(threw);
     b.back()=0xff;b[b.size()-13]=2;CHECK(!decode(b.data(),b.size()));}   // aim byte 2: refused
    Sample e=make(9,255,{});for(int i=0;i<200;++i)e.values.emplace_back(uint8_t(i),uint32_t(i+1));
    CHECK(encode({e}).size()==2+29+5*200);
    CHECK(decode(encode({e}).data(),2+29+5*200).has_value());
}
void budget(){
    Sample big=make(1,255,{});for(int i=0;i<200;++i)big.values.emplace_back(uint8_t(i),1);   // 1031 bytes
    Sample small=make(2,4,{{1,1}});                                                        // 34 bytes
    Sample big2=big;big2.key=3;
    auto b=encode({big,small,big2});
    auto got=decode(b.data(),b.size());
    CHECK(got&&got->size()==2&&(*got)[0].key==1&&(*got)[1].key==2);
    CHECK(b.size()<=PayloadMax);
    auto b2=encode({big,small},1000);   // big does not fit 1000, the small one is kept
    auto g2=decode(b2.data(),b2.size());
    CHECK(g2&&g2->size()==1&&(*g2)[0].key==2);
    CHECK(encode({big,small},10).empty());
    CHECK(encode({small},2+29+5-1).empty());
    CHECK(encode({small},2+29+5).size()==2+29+5);
    CHECK(encode({}).empty());
    // never more than PayloadMax, whatever the budget asked
    std::vector<Sample> many;for(uint64_t k=1;k<=60;++k)many.push_back(make(k,4,{{1,1}}));
    auto m=encode(many,100000);CHECK(m.size()<=PayloadMax&&m.size()>PayloadMax-40);
    auto gm=decode(m.data(),m.size());CHECK(gm&&gm->size()==(PayloadMax-2)/34);
}
template<class F> bool throws(F f){try{f();}catch(const std::invalid_argument&){return true;}return false;}
void encodeRefuses(){
    auto ok=make(1,4,{{1,1}},{2});
    CHECK(!throws([&]{encode({ok});}));
    auto bad=[&](auto mod){Sample s=ok;mod(s);return throws([&]{encode({s});});};
    CHECK(bad([](Sample& s){s.key=0;}));
    CHECK(bad([](Sample& s){s.key=KeyMax+1;}));
    CHECK(bad([](Sample& s){s.at[1]=100000.5;}));
    CHECK(bad([](Sample& s){s.at[2]=-100001;}));
    CHECK(bad([](Sample& s){s.at[0]=NAN;}));
    CHECK(bad([](Sample& s){s.at[0]=INFINITY;}));
    CHECK(bad([](Sample& s){s.heading=NAN;}));
    CHECK(bad([](Sample& s){s.heading=Pi+0.001;}));
    CHECK(!bad([](Sample& s){s.heading=Pi+1e-7;}));
    CHECK(bad([](Sample& s){s.values={{4,1}};}));
    CHECK(bad([](Sample& s){s.values={{2,1},{1,1}};}));
    CHECK(bad([](Sample& s){s.values={{1,1},{1,1}};}));
    CHECK(bad([](Sample& s){s.values={{1,0}};}));
    CHECK(bad([](Sample& s){s.rose={4};}));
    CHECK(bad([](Sample& s){s.rose={2,2};}));
    CHECK(bad([](Sample& s){s.rose={3,1};}));
    CHECK(throws([&]{Sample a=ok,b=ok;encode({a,b});}));   // one key twice would not decode
    // a bad sample is refused even when it would not have fitted
    CHECK(throws([&]{Sample s=ok;s.key=0;encode({s},1);}));
}
void putLe(std::vector<uint8_t>& o,uint64_t v,int n){for(int i=0;i<n;++i)o.push_back(uint8_t(v>>(8*i)));}
std::vector<uint8_t> raw(uint64_t key,int32_t x,uint16_t head,uint8_t records,std::vector<std::pair<uint8_t,uint32_t>> v,std::vector<uint8_t> rose){
    std::vector<uint8_t> o;putLe(o,key,7);putLe(o,uint32_t(x),4);putLe(o,0,4);putLe(o,0,4);putLe(o,head,2);putLe(o,1,4);
    o.push_back(records);o.push_back(uint8_t(v.size()));for(auto& p:v){o.push_back(p.first);putLe(o,p.second,4);}
    o.push_back(uint8_t(rose.size()));for(uint8_t r:rose)o.push_back(r);o.push_back(0);return o;}   // no aim point
std::vector<uint8_t> payload(uint8_t ver,uint8_t count,std::vector<std::vector<uint8_t>> s){
    std::vector<uint8_t> o{ver,count};for(auto& x:s)o.insert(o.end(),x.begin(),x.end());return o;}
void decodeRefuses(){
    auto g=good();
    CHECK(!refused(g));
    CHECK(!decode(nullptr,0)&&!decode(nullptr,5));
    CHECK(refused({}));CHECK(refused({Version}));
    auto v=g;v[0]=1;CHECK(refused(v));v[0]=0;CHECK(refused(v));   // version 1 (before the aim point) refused
    auto z=g;z[1]=0;CHECK(refused(z));
    auto more=g;more[1]=2;CHECK(refused(more));   // says two, holds one
    for(size_t n=0;n<g.size();++n)CHECK(refused(std::vector<uint8_t>(g.begin(),g.begin()+n)));
    auto t=g;t.push_back(0);CHECK(refused(t));
    // every rule encode enforces, on hand-made bytes
    auto okS=raw(5,100,0,10,{{1,1}},{2});
    CHECK(!refused(payload(Version,1,{okS})));
    CHECK(refused(payload(Version,1,{raw(0,100,0,10,{},{})})));
    CHECK(refused(payload(Version,1,{raw(KeyMax+1,100,0,10,{},{})})));   // 2^52 does not fit, key 7 bytes: bit 52 set
    CHECK(!refused(payload(Version,1,{raw(KeyMax,100,0,10,{},{})})));
    CHECK(refused(payload(Version,1,{raw(5,10000001,0,10,{},{})})));
    CHECK(!refused(payload(Version,1,{raw(5,10000000,0,10,{},{})})));
    CHECK(refused(payload(Version,1,{raw(5,100,0x8000,10,{},{})})));      // heading -32768 is beyond pi
    CHECK(!refused(payload(Version,1,{raw(5,100,0x8001,10,{},{})})));
    CHECK(refused(payload(Version,1,{raw(5,100,0,10,{{10,1}},{})})));    // index == records
    CHECK(refused(payload(Version,1,{raw(5,100,0,10,{{200,1}},{})})));
    CHECK(refused(payload(Version,1,{raw(5,100,0,10,{{3,1},{2,1}},{})})));
    CHECK(refused(payload(Version,1,{raw(5,100,0,10,{{3,1},{3,2}},{})})));
    CHECK(refused(payload(Version,1,{raw(5,100,0,10,{{3,0}},{})})));
    CHECK(refused(payload(Version,1,{raw(5,100,0,10,{},{10})})));
    CHECK(refused(payload(Version,1,{raw(5,100,0,10,{},{4,4})})));
    CHECK(refused(payload(Version,1,{raw(5,100,0,10,{},{4,3})})));
    CHECK(refused(payload(Version,1,{raw(5,100,0,0,{{0,1}},{})})));      // no records, a value
    CHECK(refused(payload(Version,2,{raw(5,100,0,10,{},{}),raw(5,200,0,10,{},{})})));   // key twice
    CHECK(!refused(payload(Version,2,{raw(5,100,0,10,{},{}),raw(6,200,0,10,{},{})})));
}
std::vector<uint32_t> frame(size_t n,std::vector<std::pair<size_t,uint32_t>> v={}){std::vector<uint32_t> f(n,0);for(auto& p:v)f[p.first]=p.second;return f;}
void gather(){
    Gather g;CHECK(!g.ready());
    auto s=g.take(1,{},0,0);CHECK(s.records==0&&s.values.empty()&&s.rose.empty());
    g.add(frame(8));CHECK(g.ready());
    // 0 -> 1 is a rise; a held 1 is not another
    g.add(frame(8,{{2,1}}));
    s=g.take(7,{1,2,3},0.25,0xfeed);
    CHECK(s.key==7&&s.at==Vec3({1,2,3})&&s.heading==0.25&&s.layout==0xfeed&&s.records==8);
    CHECK(s.values==(std::vector<std::pair<uint8_t,uint32_t>>{{2,1}}));
    CHECK(s.rose==std::vector<uint8_t>{2});
    g.add(frame(8,{{2,1}}));
    s=g.take(7,{},0,0);CHECK(s.rose.empty());CHECK(s.values.size()==1);      // held: no new rise, still a value
    // 0 -> 1 -> 0 within one take: reported, absent from values
    g.add(frame(8,{{4,1}}));g.add(frame(8));
    s=g.take(7,{},0,0);CHECK(s.rose==std::vector<uint8_t>{4}&&s.values.empty());
    CHECK(g.take(7,{},0,0).rose.empty());   // take clears
    // a float that becomes nonzero is not a rise; 1 -> 1 neither; 5 -> 1 neither; 0 -> 2 neither
    g.add(frame(8,{{1,bits(0.5f)},{3,5}}));g.add(frame(8,{{3,1}}));g.add(frame(8,{{0,2}}));
    s=g.take(7,{},0,0);CHECK(s.rose.empty());
    // two rises, in index order, from different frames
    g.add(frame(8));g.add(frame(8,{{6,1}}));g.add(frame(8,{{1,1}}));
    s=g.take(7,{},0,0);CHECK((s.rose==std::vector<uint8_t>{1,6}));
    // a rise held back for a take, then a count change starts over
    g.add(frame(8));g.add(frame(8,{{2,1}}));
    g.add(frame(9));
    s=g.take(7,{},0,0);CHECK(s.records==9&&s.rose.empty());
    g.add(frame(9,{{8,1}}));
    s=g.take(7,{},0,0);CHECK(s.rose==std::vector<uint8_t>{8});
    // a count change does not make the new frame's 1s rises
    g.add(frame(5,{{0,1}}));s=g.take(7,{},0,0);CHECK(s.rose.empty()&&s.records==5);
    // the first frame after construction has no rises either
    Gather h;h.add(frame(3,{{1,1}}));s=h.take(1,{},0,0);CHECK(s.rose.empty()&&s.values.size()==1);
    // cap
    h.add(frame(300,{{254,1},{255,1},{299,4}}));
    s=h.take(1,{},0,0);CHECK(s.records==255&&s.values.size()==1&&s.values[0].first==254);
    h.add(frame(300));h.add(frame(300,{{254,1},{280,1}}));
    s=h.take(1,{},0,0);CHECK(s.rose==std::vector<uint8_t>{254});
    CHECK(decode(encode({s}).data(),encode({s}).size()).has_value());
    // reset
    h.reset();CHECK(!h.ready());s=h.take(1,{},0,0);CHECK(s.records==0);
    h.add(frame(3));CHECK(h.ready());
    // the sample is what the wire takes
    Gather w;w.add(frame(20));w.add(frame(20,{{3,1},{9,bits(1.5f)}}));w.add(frame(20,{{9,bits(1.5f)}}));
    s=w.take(5,{1,2,3},-1,9);auto b=encode({s});auto d=decode(b.data(),b.size());
    CHECK(d&&(*d)[0].values.size()==1&&(*d)[0].rose==std::vector<uint8_t>{3});
}
void planning(){
    const uint32_t f=bits(2.5f);
    Sample s=make(1,6,{{1,1},{2,f},{4,1}},{1,3,4});
    // dest: 0 nothing; 1 already 1; 2 other float; 3 stale bool 1; 4 stale float; 5 stale float
    std::vector<uint32_t> d{0,1,bits(7.f),1,bits(9.f),0};
    auto ops=plan(s,d,false);
    CHECK((ops==std::vector<Op>{{2,OpKind::Float,f},{3,OpKind::Bool,0},{4,OpKind::Bool,1}}));
    auto p=plan(s,d,true);
    // pulses: rose 1 (v 1: no), 3 (v 0: yes), 4 (v 1: no)
    CHECK((p==std::vector<Op>{{2,OpKind::Float,f},{3,OpKind::Bool,0},{4,OpKind::Bool,1},{3,OpKind::Pulse,1}}));
    // a stale float goes to Float 0, a stale bool to Bool 0
    Sample z=make(1,3,{});
    CHECK((plan(z,{bits(3.f),1,0},false)==std::vector<Op>{{0,OpKind::Float,0},{1,OpKind::Bool,0}}));
    CHECK((plan(z,{2,1,0},false)==std::vector<Op>{{0,OpKind::Float,0},{1,OpKind::Bool,0}}));
    // v==1 is a Bool even over a float; any other v a Float, even over a bool
    Sample o=make(1,2,{{0,1},{1,bits(1.5f)}});
    CHECK((plan(o,{bits(1.f)+5,1},false)==std::vector<Op>{{0,OpKind::Bool,1},{1,OpKind::Float,bits(1.5f)}}));
    // equal: nothing, even with pulses of a rose that is set
    CHECK(plan(o,{1,bits(1.5f)},true).empty());
    // pulse only when v==0: a rose index the sample holds at 0, even when dest is 0
    Sample r=make(1,4,{{2,1}},{0,2,3});
    CHECK((plan(r,{0,0,1,0},true)==std::vector<Op>{{0,OpKind::Pulse,1},{3,OpKind::Pulse,1}}));
    CHECK(plan(r,{0,0,1,0},false).empty());
    // pulses come after all the others, in index order
    CHECK((plan(r,{0,0,0,1},true)==std::vector<Op>{{2,OpKind::Bool,1},{3,OpKind::Bool,0},{0,OpKind::Pulse,1},{3,OpKind::Pulse,1}}));
    // skip: no op, no pulse for the skipped; short skip means not skipped
    std::vector<bool> skip{true,false,true,false};
    CHECK((plan(r,{0,0,0,1},true,&skip)==std::vector<Op>{{3,OpKind::Bool,0},{3,OpKind::Pulse,1}}));
    std::vector<bool> shortSkip{true};
    CHECK((plan(r,{0,0,0,1},true,&shortSkip)==std::vector<Op>{{2,OpKind::Bool,1},{3,OpKind::Bool,0},{3,OpKind::Pulse,1}}));
    // a size mismatch writes nothing
    CHECK(plan(r,{0,0,0},true).empty());CHECK(plan(r,{0,0,0,0,0},true).empty());
    CHECK(plan(make(1,0,{}),{},true).empty());
    // plan, applied, makes dest equal the sample's values (a model of the setters)
    Sample m=make(1,6,{{0,1},{3,f},{5,1}},{1,2});
    std::vector<uint32_t> dst{0,1,1,bits(4.f),bits(1.f)+9,0};
    for(const auto& op:plan(m,dst,false))dst[op.index]=op.raw;
    std::vector<uint32_t> want(6,0);for(auto& v:m.values)want[v.first]=v.second;
    CHECK(dst==want);
}
}
int main(){
    hash();roundTrip();budget();encodeRefuses();decodeRefuses();gather();planning();
    if(failures){std::fprintf(stderr,"enemyanim: %d checks failed\n",failures);return 1;}
    std::puts("enemyanim: all checks passed");
    return 0;
}
