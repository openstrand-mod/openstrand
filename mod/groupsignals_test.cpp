// Signals in group play (groupsignals.h), without a game: the gauges in the presence bytes, the sender's steadiness,
// the status component's reader, the lines and voices told of the players near, and each player's tag text.
#include "groupsignals.h"
#include "testmode.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
using namespace mod::groupsignals;
using mod::notice::Kind;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"groupsignals oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
static std::vector<Kind> kinds(const Step& s){std::vector<Kind> k;for(auto& l:s.lines)k.push_back(l.kind);return k;}
static Seen seen(uint64_t id,const char* name,uint16_t flags,double metres=10,bool shown=true){Seen s;s.id=id;s.name=name;s.flags=flags;s.metres=metres;s.shown=shown;return s;}
int main(){
    {   // The bytes: percent and state bit; 255 (the core's default) and an unknown percent with no state say nothing.
        CHECK(gauge(90,false)==90&&gauge(40,true)==(40|0x80)&&gauge(100,false)==100&&gauge(0,true)==0x80);
        CHECK(gauge(mod::signals::Unknown,false)==UnknownPercent&&gauge(101,false)==UnknownPercent);
        CHECK(!vitalsOf(Nothing,Nothing)&&!vitalsOf(UnknownPercent,UnknownPercent)&&!vitalsOf(Nothing,UnknownPercent));
        auto v=vitalsOf(gauge(90,true),gauge(40,false));
        CHECK(v&&v->blood==90&&v->stamina==40&&v->overloaded&&!v->unsteady);
        v=vitalsOf(Nothing,gauge(55,true));
        CHECK(v&&v->blood==mod::signals::Unknown&&v->stamina==55&&!v->overloaded&&v->unsteady);
        v=vitalsOf(120,7);CHECK(v&&v->blood==mod::signals::Unknown&&v->stamina==7);   // a percent over 100 is not one
        {auto w=*vitalsOf(gauge(90,true),gauge(40,false));CHECK(mod::signals::label(u"Ann",&w)==u"Ann  B90 S40 heavy");}
    }
    {   // The sender: steps of 5 with hysteresis, empty and full exactly, a state after 600 ms, nothing read = 255.
        GaugeSender g;mod::signals::Raw r;
        CHECK(g.tick(0,r)==std::make_pair(Nothing,Nothing));
        r.blood=0.91f;r.stamina=0.42f;auto b=g.tick(10,r);CHECK(b.first==90&&b.second==40);
        r.blood=0.88f;r.stamina=0.44f;b=g.tick(20,r);CHECK(b.first==90&&b.second==40);   // within a step: unchanged
        r.blood=0.84f;b=g.tick(30,r);CHECK(b.first==85);
        r.stamina=1.f;b=g.tick(40,r);CHECK(b.second==100);
        r.stamina=0.f;b=g.tick(50,r);CHECK(b.second==0);
        r.overloaded=true;b=g.tick(100,r);CHECK(!(b.first&StateBit));
        b=g.tick(699,r);CHECK(!(b.first&StateBit));
        b=g.tick(700,r);CHECK((b.first&StateBit)&&(b.first&0x7f)==85&&g.shown().overloaded);
        r.overloaded=false;r.unsteady=true;g.tick(800,r);b=g.tick(1400,r);CHECK(!(b.first&StateBit)&&(b.second&StateBit));
        r.blood.reset();r.stamina.reset();r.unsteady=false;g.tick(1500,r);b=g.tick(2100,r);CHECK(b==std::make_pair(Nothing,Nothing));
    }
    {   // The reader: S+0xc0 of S+0xc4 and S+0x110 of S+0x104; nothing for a bad pair or no component.
        std::vector<unsigned char> mem(0x1000);const uint64_t base=0x10000,S=base+0x200;
        mod::discovery::Sampler s{[&](uint64_t a,void* p,size_t n){if(a<base||a-base>mem.size()||n>mem.size()-(a-base))return false;std::memcpy(p,mem.data()+(a-base),n);return true;},base};
        auto put=[&](uint64_t at,float v){std::memcpy(mem.data()+(at-base),&v,4);};
        put(S+mod::testmode::BloodValue,750);put(S+mod::testmode::BloodMax,1000);put(S+mod::testmode::StaminaValue,30);put(S+mod::testmode::StaminaMax,120);
        auto r=readGauges(s,S);CHECK(r.blood&&*r.blood==0.75f&&r.stamina&&*r.stamina==0.25f);
        CHECK(!readGauges(s,0).blood&&!readGauges(s,base+0x5000).stamina);
        put(S+mod::testmode::BloodValue,1001);CHECK(!readGauges(s,S).blood);   // over its maximum
        put(S+mod::testmode::BloodMax,2e6f);put(S+mod::testmode::BloodValue,5);CHECK(!readGauges(s,S).blood);   // no gauge
        CHECK(!rate(-1,10)&&!rate(1,0)&&!rate(1,-5)&&rate(0,10)==0.f&&rate(10,10)==1.f);
    }
    {   // Down and up, caught and free, each told once, with the player's name; nothing of this porter's own id.
        Watch w;const uint64_t t=1000000;
        auto s=w.tick(t,7,{seen(7,"Me",ds::Down),seen(11,"Ann",0),seen(12,"Bob",0)});CHECK(s.lines.empty()&&w.watched()==2);
        s=w.tick(t+100,7,{seen(7,"Me",ds::Down|ds::Caught|ds::Call),seen(11,"Ann",ds::Down),seen(12,"Bob",ds::Caught)});
        CHECK(kinds(s)==std::vector<Kind>({Kind::Down,Kind::Caught})&&s.lines[0].name=="Ann"&&s.lines[0].id==11&&s.lines[1].name=="Bob");
        s=w.tick(t+200,7,{seen(11,"Ann",ds::Down),seen(12,"Bob",ds::Caught)});CHECK(s.lines.empty());   // held: nothing again
        s=w.tick(t+300,7,{seen(11,"Ann",0),seen(12,"Bob",0)});CHECK(kinds(s)==std::vector<Kind>({Kind::Up,Kind::Free}));
        // Caught, then down in the catcher fight: "down", and no "free" when he is let go while down.
        s=w.tick(t+400,7,{seen(12,"Bob",ds::Caught)});CHECK(kinds(s)==std::vector<Kind>({Kind::Caught}));
        s=w.tick(t+500,7,{seen(12,"Bob",ds::Down)});CHECK(kinds(s)==std::vector<Kind>({Kind::Down}));
        s=w.tick(t+600,7,{seen(12,"Bob",0)});CHECK(kinds(s)==std::vector<Kind>({Kind::Up}));
        CHECK(w.watched()==1);   // Ann went out of the list: forgotten
    }
    {   // First seen while down: told. Forgotten when out of reach or of unknown distance; hidden: kept, nothing told.
        Watch w;const uint64_t t=5000000;
        auto s=w.tick(t,7,{seen(11,"Ann",ds::Down)});CHECK(kinds(s)==std::vector<Kind>({Kind::Down}));
        s=w.tick(t+10,7,{seen(11,"Ann",ds::Down,Watch::NoticeMetres+1)});CHECK(s.lines.empty()&&w.watched()==0);
        s=w.tick(t+20,7,{seen(11,"Ann",0,Watch::NoticeMetres+1)});CHECK(s.lines.empty());   // no "up" from out of reach
        s=w.tick(t+30,7,{seen(11,"Ann",0,-1)});CHECK(s.lines.empty()&&w.watched()==0);
        s=w.tick(t+40,7,{seen(11,"Ann",0)});CHECK(s.lines.empty()&&w.watched()==1);
        s=w.tick(t+50,7,{seen(11,"Ann",ds::Down,10,false)});CHECK(s.lines.empty()&&w.watched()==1);   // hidden
        s=w.tick(t+60,7,{seen(11,"Ann",ds::Down)});CHECK(kinds(s)==std::vector<Kind>({Kind::Down}));
    }
    {   // A call: a line at most every 8 s per player, a voice within 80 m at most every 4 s.
        Watch w;const uint64_t t=9000000;
        auto s=w.tick(t,7,{seen(11,"Ann",ds::Call,20),seen(12,"Bob",ds::Call,Watch::ShoutMetres+5)});
        CHECK(kinds(s)==std::vector<Kind>({Kind::Call,Kind::Call})&&s.voices==std::vector<uint64_t>({11}));
        s=w.tick(t+100,7,{seen(11,"Ann",ds::Call,20)});CHECK(s.lines.empty()&&s.voices.empty());   // the same call
        s=w.tick(t+200,7,{seen(11,"Ann",0,20)});
        s=w.tick(t+3000,7,{seen(11,"Ann",ds::Call,20)});CHECK(s.lines.empty()&&s.voices.empty());   // too soon for both
        s=w.tick(t+3100,7,{seen(11,"Ann",0,20)});
        s=w.tick(t+4100,7,{seen(11,"Ann",ds::Call,20)});CHECK(s.lines.empty()&&s.voices==std::vector<uint64_t>({11}));
        s=w.tick(t+4200,7,{seen(11,"Ann",0,20)});
        s=w.tick(t+8100,7,{seen(11,"Ann",ds::Call,20)});CHECK(kinds(s)==std::vector<Kind>({Kind::Call})&&s.voices.size()==1);
    }
    {   // At most 12 lines a minute for everybody; a "down" not told has no "up"; the rest of the minute frees room.
        Watch w;const uint64_t t=20000000;std::vector<Seen> up,down;
        for(uint64_t i=0;i<14;++i){up.push_back(seen(100+i,"P",0));down.push_back(seen(100+i,"P",ds::Down));}
        w.tick(t,7,up);auto s=w.tick(t+10,7,down);CHECK(s.lines.size()==Watch::LinesPerMinute&&w.dropped()==2);
        s=w.tick(t+20,7,up);CHECK(s.lines.size()==Watch::LinesPerMinute);   // every "up" that closes a told "down"
        for(auto& l:s.lines)CHECK(l.kind==Kind::Up&&l.id<100+Watch::LinesPerMinute);
        s=w.tick(t+30,7,down);CHECK(s.lines.empty());
        s=w.tick(t+10+Watch::MinuteMs,7,up);s=w.tick(t+20+Watch::MinuteMs,7,down);CHECK(s.lines.size()==Watch::LinesPerMinute);
        // Voices: 12 a minute in all.
        Watch v;std::vector<Seen> quiet,calling;
        for(uint64_t i=0;i<14;++i){quiet.push_back(seen(200+i,"Q",0));calling.push_back(seen(200+i,"Q",ds::Call));}
        v.tick(t,7,quiet);s=v.tick(t+10,7,calling);CHECK(s.voices.size()==Watch::VoicesPerMinute);
    }
    {   // Tags: one pacer per player, a new text at most every 2 s, forgotten when not kept.
        Tags tags;const uint64_t t=30000000;mod::signals::Vitals a;a.blood=90;a.stamina=40;
        CHECK(tags.text(11,t,u"Ann",&a)==u"Ann  B90 S40"&&tags.text(12,t,u"Bob",nullptr)==u"Bob");
        a.stamina=35;CHECK(tags.text(11,t+500,u"Ann",&a)==u"Ann  B90 S40"&&tags.text(11,t+2000,u"Ann",&a)==u"Ann  B90 S35");
        tags.keep({11});CHECK(tags.size()==1);
    }
    {   // Markers on the players near who need help: down (a down mark), else caught (a caught mark), at his place, for as
        // long as the flag holds; none for himself, one not shown, beyond reach or of unknown distance.
        auto at=[](Seen s,double x,double y,double z){s.at={x,y,z};return s;};
        std::vector<Seen> v{at(seen(2,"Ann",ds::Down),10,20,30),at(seen(3,"Bob",ds::Caught),40,50,60),at(seen(4,"Cee",ds::Down|ds::Caught),1,2,3),
                            at(seen(5,"Dee",0),7,7,7),at(seen(6,"Eve",ds::Down,10,false),8,8,8),at(seen(7,"Fay",ds::Down,301),9,9,9),
                            at(seen(8,"Gus",ds::Caught,-1),9,9,9),at(seen(1,"Me",ds::Down),0,0,0),at(seen(9,"Hal",ds::Call),5,5,5)};
        auto m=helpMarks(1,v);
        CHECK(m.size()==3);
        CHECK(m.size()==3&&m[0].id==mod::hudmarkers::helpId(2,false)&&m[0].x==10&&m[0].y==20&&m[0].z==30);
        CHECK(m.size()==3&&m[1].id==mod::hudmarkers::helpId(3,true)&&m[1].x==40&&(m[1].id>>48)==mod::hudmarkers::HelpCaughtTag);
        CHECK(m.size()==3&&m[2].id==mod::hudmarkers::helpId(4,false)&&(m[2].id>>48)==mod::hudmarkers::HelpDownTag);   // down and caught: down
        CHECK(mod::hudmarkers::ownId(m[0].id)&&mod::hudmarkers::helpId(2,false)!=mod::hudmarkers::helpId(2,true));
        v[0].flags=0;v[1].flags=0;v[2].flags=ds::Caught;   // Ann up, Bob free, Cee still held: only Cee's, now caught
        m=helpMarks(1,v);CHECK(m.size()==1&&m[0].id==mod::hudmarkers::helpId(4,true));
        v[2].at={std::nan(""),0,0};CHECK(helpMarks(1,v).empty());
    }
    if(failures)return 1;
    std::puts("groupsignals: the gauges in presence, the sender, the reader, the lines and voices of the players near, the tags, the help marks");
    return 0;
}
