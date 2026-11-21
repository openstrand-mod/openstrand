// Gestures (gestures.h), without a game: the quick keys and the messages they send, when this porter may gesture, the
// pace, whether the game played it, and that a gesture the porter plays reaches the other players' bodies through the
// mirrored animation controls (controls.h) whole: the action flag, its type, and the one-frame pulses that start it.
#include "gestures.h"
#include "controls.h"
#include <cstdio>
#include <cstring>
#include <set>
using namespace mod;
namespace {
unsigned failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"gestures oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)
unsigned boolIndex(const char* n){for(unsigned i=0;i<controls::BoolCount;++i)if(controls::BoolNames[i]&&!std::strcmp(controls::BoolNames[i],n))return i;
    std::fprintf(stderr,"gestures oracle: no %s\n",n);++failures;return 0;}
unsigned floatIndex(const char* n){for(unsigned i=0;i<controls::FloatCount;++i)if(controls::FloatNames[i]&&!std::strcmp(controls::FloatNames[i],n))return i;
    std::fprintf(stderr,"gestures oracle: no %s\n",n);++failures;return 0;}
using Bits=std::array<uint8_t,ds::AnimationBoolBytes>;using Floats=std::array<float,ds::AnimationFloats>;
Bits bits(std::initializer_list<const char*> on){Bits b{};for(auto n:on)controls::setBit(b,boolIndex(n),true);return b;}
size_t count(const std::vector<controls::Write>& w,bool isBool,unsigned i,bool trigger){size_t n=0;for(auto& x:w)if(x.isBool==isBool&&x.index==i&&x.trigger==trigger)++n;return n;}
const controls::Write* held(const std::vector<controls::Write>& w,bool isBool,unsigned i){for(auto& x:w)if(x.isBool==isBool&&x.index==i&&!x.trigger)return &x;return nullptr;}

void table(){
    // The game's own enum values the gesture action writes (the player's registration, ds.exe 0x188416f / 0x1884fca).
    CHECK(boolIndex("Is_InGameGesture")==0x38&&floatIndex("InGameGesture_Type")==0x31&&boolIndex("Action_Rewind")==0x29&&boolIndex("Action_Rewind_Long")==0x42);
    // NumPad 1-5, in order; each key one gesture; the messages the player's handler turns into gesture requests.
    std::set<std::pair<uint32_t,int32_t>> seen;
    for(size_t i=0;i<gestures::Count;++i){auto& g=gestures::Table[i];
        CHECK(g.key==0x61+i&&gestures::forKey(g.key)==&g&&gestures::indexOf(&g)==int(i));
        CHECK(seen.insert({g.message,g.arg}).second);}
    CHECK(!gestures::forKey(0x60)&&!gestures::forKey(0x66)&&!gestures::forKey('B')&&!gestures::forKey('L')&&gestures::indexOf(nullptr)==-1);
    gestures::Gesture unrelated{};CHECK(gestures::indexOf(&unrelated)==-1);
    auto& t=gestures::Table;
    CHECK(t[0].message==0x26c38479u&&t[0].kind==7&&t[0].type==4.f);
    CHECK(t[1].message==0x46fe4b26u&&t[1].arg==0&&t[2].arg==1&&t[3].arg==2&&t[1].kind==6&&t[3].type==3.f);
    CHECK(t[4].message==0x42b1876cu&&t[4].kind==5);
}
void busy(){
    CHECK(!gestures::busy(Bits{}));
    CHECK(!gestures::busy(bits({"DSMove","Is_Crouch","Is_LeftFoot","Sprint"})));   // walking, crouching, sprinting: the game decides
    for(auto n:{"Is_Vehicle","Is_Dead","Is_Fall","Is_Jump","Is_Drag","Is_PrivateRoom","Is_InGameGesture","Is_TakeABreak","Is_Slide","Gun_Hold","Is_Drink","Is_Harmonica"}){
        auto why=gestures::busy(bits({"DSMove",n}));CHECK(why&&!std::strcmp(why,n));}
}
void pace(){
    gestures::Pacer p;
    CHECK(p.accept(1000)&&!p.accept(2999)&&p.accept(3000));                                 // one every 2 s
    gestures::Pacer q;unsigned n=0;for(uint64_t t=0;t<60000;t+=2000)n+=q.accept(10000+t);
    CHECK(n==gestures::Pacer::PerMinute&&q.accept(10000+60000));                          // ten a minute
    gestures::Pacer r;CHECK(r.accept(5000)&&r.accept(1000));                                 // a clock going back does not lock it
}
void deciding(){
    auto& g=gestures::Table[0];gestures::Pacer p;gestures::Situation s;
    CHECK(!gestures::decide(g,s,p,100).request);                                            // not in play
    s.inPlay=true;auto d=gestures::decide(g,s,p,100);CHECK(!d.request&&d.why.find("unreadable")!=std::string::npos);
    s.controlsRead=true;s.held=bits({"Is_Vehicle"});d=gestures::decide(g,s,p,100);CHECK(!d.request&&d.why.find("Is_Vehicle")!=std::string::npos);
    s.held=bits({"DSMove"});CHECK(gestures::decide(g,s,p,100).request);
    d=gestures::decide(g,s,p,900);CHECK(!d.request&&d.why.find("2 s")!=std::string::npos);  // the pace
    gestures::Pacer fresh;s.held=bits({"Is_InGameGesture"});CHECK(!gestures::decide(g,s,fresh,0).request&&fresh.accept(0));   // a refused press does not spend the pace
}
void watching(){
    gestures::Watch w;Floats f{};unsigned type=floatIndex("InGameGesture_Type"),variant=floatIndex("Temporary_Float0");
    CHECK(!w.sample(Bits{},f,0));
    w.requested(2,1000);CHECK(w.pending()&&!w.sample(Bits{},f,1500));
    f[type]=3;f[variant]=1;auto o=w.sample(bits({"Is_InGameGesture"}),f,1600);
    CHECK(o&&o->gesture==2&&o->played&&o->type==3&&o->variant==1&&o->afterMs==600&&!w.pending());
    CHECK(gestures::line(*o)=="GESTURE 3 played after 600 ms: InGameGesture_Type 3, Temporary_Float0 1");
    w.requested(0,5000);CHECK(!w.sample(Bits{},f,6999));o=w.sample(Bits{},f,7000);
    CHECK(o&&!o->played&&o->gesture==0&&gestures::line(*o).rfind("GESTURE 1 not played within 2000 ms",0)==0);
    w.requested(0,8000);w.requested(4,8500);o=w.sample(bits({"Is_InGameGesture"}),f,8600);CHECK(o&&o->gesture==4&&o->afterMs==100);
    // A stalled tick or unreadable controls cannot credit an unrelated, later gesture to the old request.
    w.requested(0,9000);o=w.sample(bits({"Is_InGameGesture"}),f,11001);
    CHECK(o&&!o->played&&o->afterMs==2001&&!w.pending());
}
void seen(){
    gestures::Seen s;ds::Animation a;unsigned on=boolIndex("Is_InGameGesture"),type=floatIndex("InGameGesture_Type");
    CHECK(!s.feed(7,a));
    controls::setBit(a.held,on,true);a.floats[type]=4;auto t=s.feed(7,a);CHECK(t&&*t==4);
    CHECK(!s.feed(7,a)&&!s.feed(7,a));                                                       // still gesturing: once
    CHECK(s.feed(8,a));                                                                      // another player's own
    ds::Animation brief;controls::setBit(brief.rose,on,true);brief.floats[type]=3;t=s.feed(9,brief);CHECK(t&&*t==3);   // on and off between samples
    ds::Animation off;CHECK(!s.feed(7,off));CHECK(s.feed(7,a));                              // a second gesture
    s.forget(7);CHECK(s.feed(7,a));
}
// The porter's frames as the light reader sees them (every game frame), sent every 50 ms tick; the receiver's plan
// for the body (the partner's and every other player's body use controls::plan).
void mirrored(){
    const unsigned on=boolIndex("Is_InGameGesture"),rewind=boolIndex("Action_Rewind"),rewindLong=boolIndex("Action_Rewind_Long");
    const unsigned type=floatIndex("InGameGesture_Type");
    CHECK(!controls::skipBool(on)&&!controls::skipBool(rewindLong)&&!controls::skipFloat(type)&&!controls::continuous(type));
    // The gesture action's entry (0x277dbe3..): Action_Rewind and Action_Rewind_Long pulsed for one frame, Is_InGameGesture
    // set and held, InGameGesture_Type set.
    controls::Gather g;Floats idle{},gesturing{};gesturing[type]=4;
    g.add(bits({"DSMove"}),idle);auto before=g.current();g.sent();
    g.add(bits({"DSMove"}),idle);
    g.add(bits({"Is_InGameGesture","Action_Rewind","Action_Rewind_Long"}),gesturing);   // the entry frame
    g.add(bits({"Is_InGameGesture"}),gesturing);g.add(bits({"Is_InGameGesture"}),gesturing);
    auto sample=g.current();g.sent();
    auto w=controls::plan(&before,sample,true);
    CHECK(held(w,true,on)&&held(w,true,on)->value==1);
    CHECK(held(w,false,type)&&held(w,false,type)->value==4);
    CHECK(count(w,true,rewind,true)==1&&count(w,true,rewindLong,true)==1);                  // both pulses given once
    // The next sample, still gesturing: nothing again (no second start).
    g.add(bits({"Is_InGameGesture"}),gesturing);auto still=g.current();g.sent();
    auto again=controls::plan(&sample,still,true);CHECK(!held(again,true,on)&&!count(again,true,rewind,true)&&!count(again,true,rewindLong,true));
    // A short gesture, on and off between two sends: the body still gets it as a pulse, with its type.
    controls::Gather h;h.add(bits({}),idle);auto quiet=h.current();h.sent();
    h.add(bits({"Is_InGameGesture","Action_Rewind","Action_Rewind_Long"}),gesturing);h.add(bits({}),gesturing);
    auto brief=h.current();auto b=controls::plan(&quiet,brief,true);
    CHECK(count(b,true,on,true)==1&&count(b,true,rewindLong,true)==1&&count(b,true,rewind,true)==1&&held(b,false,type)&&held(b,false,type)->value==4);
    // Between two samples the type steps (a kind, not a rate): never a blend of two gestures.
    ds::AnimationShown s;s.animation=sample;s.animation.floats[type]=3;s.between=true;s.next=sample;s.fraction=.5f;
    CHECK(controls::blend(s).floats[type]==3);
}
}
int main(){
    table();busy();pace();deciding();watching();seen();mirrored();
    if(failures){std::fprintf(stderr,"%u gestures checks failed\n",failures);return 1;}
    std::puts("gestures: keys and messages, the busy porter, the pace, the watch, the gesture through the mirror");
    return 0;
}
