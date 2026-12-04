// The relay envelope (relay.h, the shared base of the broadcast envelope): every message survives the wire and every
// malformed datagram is refused whole.
#include "../relay.h"
#include <cstdio>
#include <cstring>
using namespace ds::relay;
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"relay oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)
template<class F> static bool throws(F f){try{f();}catch(const std::invalid_argument&){return true;}return false;}
static Error parseBuffer(const Buffer& b,Message& m){return parse(b.data(),b.size(),m);}
static Error parseBuffer(const Buffer& b){Message m;return parseBuffer(b,m);}
static Hello sampleHello(){
    Hello h;h.id=0x1122334455667788ull;h.token="Group-key_1";h.nickname="Sam Porter";h.sequence=7;h.stream=3;h.ack=9;h.area=42;
    h.havePosition=true;h.position={1234.56,-80.25,-99999.99};return h;}

static void wire(){
    {   // HELLO: the layout, byte for byte where it matters, and the way back.
        auto h=sampleHello();auto b=encode(h);CHECK(b.size()==HelloSize&&HelloSize==112);
        CHECK(!std::memcmp(b.data(),"DSR1",4)&&b[4]==1&&b[5]==0&&b[6]==1&&b[7]==0);
        CHECK(b[8]==0x88&&b[15]==0x11);CHECK(!std::memcmp(b.data()+16,"Group-key_1",11)&&b[27]==0&&b[47]==0);
        CHECK(b[48]==7&&b[52]==3&&b[56]==9&&b[60]==42&&b[64]==1);
        CHECK(b[68]==0x40&&b[69]==0xe2&&b[70]==0x01&&b[71]==0);   // 123456 cm
        CHECK(!std::memcmp(b.data()+80,"Sam Porter",10)&&b[90]==0);
        Message m;CHECK(parseBuffer(b,m)==Error::None&&m.type==Type::Hello);auto& g=m.hello;
        CHECK(g.id==h.id&&g.token==h.token&&g.nickname==h.nickname&&g.sequence==7&&g.stream==3&&g.ack==9&&g.area==42&&g.havePosition);
        for(unsigned i=0;i<3;++i)CHECK(std::fabs(g.position[i]-h.position[i])<=.005+1e-9);
        // No position: the place is not sent at all.
        h.havePosition=false;b=encode(h);for(size_t i=68;i<80;++i)CHECK(b[i]==0);
        CHECK(parseBuffer(b,m)==Error::None&&!m.hello.havePosition);
        // The widest texts and the edge of the map.
        h=sampleHello();h.token=std::string(32,'k');h.nickname=std::string(32,'n');h.position={100000,-100000,0};
        CHECK(parseBuffer(encode(h),m)==Error::None&&m.hello.token.size()==32&&m.hello.nickname.size()==32&&m.hello.position[0]==100000);
        h.token.clear();h.nickname.clear();CHECK(parseBuffer(encode(h),m)==Error::None&&m.hello.token.empty()&&m.hello.nickname.empty());
    }
    {   // The other messages.
        Message m;
        Welcome w;w.id=5;w.sequence=11;w.stream=0xfffffff0u;w.enterMetres=150;w.leaveMetres=200;w.timeoutSeconds=10;w.nearby=3;
        auto b=encode(w);CHECK(b.size()==WelcomeSize&&parseBuffer(b,m)==Error::None&&m.type==Type::Welcome);
        CHECK(m.welcome.id==5&&m.welcome.sequence==11&&m.welcome.stream==0xfffffff0u&&m.welcome.enterMetres==150&&m.welcome.leaveMetres==200&&m.welcome.timeoutSeconds==10&&m.welcome.nearby==3);
        Refused r;r.id=6;r.sequence=12;r.reason=Refusal::IdInUse;b=encode(r);
        CHECK(b.size()==RefusedSize&&parseBuffer(b,m)==Error::None&&m.type==Type::Refused&&m.refused.id==6&&m.refused.sequence==12&&m.refused.reason==Refusal::IdInUse);
        Roster o;o.stream=4;o.first=100;o.events={{true,8,"Ann"},{false,9,""},{true,10,std::string(32,'x')}};b=encode(o);
        CHECK(b.size()==RosterHeader+10+3+10+10+32&&parseBuffer(b,m)==Error::None&&m.type==Type::Roster&&m.roster.stream==4&&m.roster.first==100&&m.roster.events.size()==3);
        CHECK(m.roster.events[0].enter&&m.roster.events[0].id==8&&m.roster.events[0].nickname=="Ann"&&!m.roster.events[1].enter&&m.roster.events[1].id==9&&m.roster.events[2].nickname.size()==32);
        o.events.assign(RosterEventsMax,{true,77,std::string(32,'y')});b=encode(o);
        CHECK(b.size()<=MaxDatagram&&parseBuffer(b,m)==Error::None&&m.roster.events.size()==RosterEventsMax);
        Bye y;y.id=13;y.token="t";b=encode(y);CHECK(b.size()==ByeSize&&parseBuffer(b,m)==Error::None&&m.type==Type::Bye&&m.bye.id==13&&m.bye.token=="t");
    }
    // Refusals. Every sample cut short at any length, or with one byte more, is refused.
    Roster roster;roster.stream=1;roster.first=1;roster.events={{true,8,"Ann"},{false,9,""}};
    Welcome welcome;welcome.id=5;Refused refused;refused.id=5;refused.reason=Refusal::Full;Bye bye;bye.id=5;
    std::vector<Buffer> samples={encode(sampleHello()),encode(welcome),encode(refused),encode(roster),encode(bye)};
    for(auto& s:samples){
        for(size_t n=0;n<s.size();++n){Message m;CHECK(parse(s.data(),n,m)!=Error::None);}
        auto more=s;more.push_back(0);CHECK(parseBuffer(more)==Error::Length);
        auto v=s;v[4]=2;CHECK(parseBuffer(v)==Error::Version);v=s;v[5]=1;CHECK(parseBuffer(v)==Error::Version);
        v=s;v[0]='X';CHECK(parseBuffer(v)==Error::Magic);v=s;v[7]=1;CHECK(parseBuffer(v)==Error::Reserved);
        v=s;v[6]=0;CHECK(parseBuffer(v)==Error::Type);v[6]=8;CHECK(parseBuffer(v)==Error::Type);v[6]=255;CHECK(parseBuffer(v)==Error::Type);
        if(s[6]!=uint8_t(Type::Roster)){v=s;std::fill(v.begin()+8,v.begin()+16,uint8_t(0));CHECK(parseBuffer(v)==Error::Range);}   // player id 0
    }
    {Message m;CHECK(parse(nullptr,0,m)==Error::Length);}
    {   // The retired DATA and RELAYED types (5, 6) are no longer understood.
        Buffer b(40,0);b[0]='D';b[1]='S';b[2]='R';b[3]='1';b[4]=1;b[8]=1;
        for(uint8_t t:{5,6}){b[6]=t;CHECK(parseBuffer(b)==Error::Type);}}
    {   // HELLO fields.
        auto good=encode(sampleHello());auto put32=[](Buffer& b,size_t at,int32_t v){for(unsigned i=0;i<4;++i)b[at+i]=uint8_t(uint32_t(v)>>(8*i));};
        for(size_t axis=0;axis<3;++axis)for(int32_t cm:{10000001,-10000001,INT32_MAX,INT32_MIN}){auto b=good;put32(b,68+4*axis,cm);CHECK(parseBuffer(b)==Error::Range);}
        {auto b=good;put32(b,68,10000000);put32(b,72,-10000000);CHECK(parseBuffer(b)==Error::None);}
        {auto b=good;b[64]=2;CHECK(parseBuffer(b)==Error::Reserved);b[64]=1;b[66]=1;CHECK(parseBuffer(b)==Error::Reserved);}
        {auto b=good;b[64]=0;CHECK(parseBuffer(b)==Error::Reserved);}                       // a place without the flag
        {auto b=good;b[16+3]='/';CHECK(parseBuffer(b)==Error::Text);b=good;b[16+3]=' ';CHECK(parseBuffer(b)==Error::Text);}
        {auto b=good;b[16+20]='a';CHECK(parseBuffer(b)==Error::Text);}                       // text after the padding began
        {auto b=good;b[80+2]=0x1f;CHECK(parseBuffer(b)==Error::Text);b[80+2]=0x7f;CHECK(parseBuffer(b)==Error::Text);b[80+2]='\n';CHECK(parseBuffer(b)==Error::Text);}
        {auto b=good;b[80+20]='a';CHECK(parseBuffer(b)==Error::Text);}
        {auto b=encode(bye);b[16]='*';CHECK(parseBuffer(b)==Error::Text);}
    }
    {   // ROSTER fields.
        auto good=encode(roster);
        {auto b=good;b[16]=0;CHECK(parseBuffer(b)!=Error::None);b[16]=3;CHECK(parseBuffer(b)==Error::Length);b[16]=1;CHECK(parseBuffer(b)==Error::Length);b[16]=25;CHECK(parseBuffer(b)==Error::Range);}
        {auto b=good;b[18]=1;CHECK(parseBuffer(b)==Error::Reserved);}
        {auto b=good;b[20]=3;CHECK(parseBuffer(b)==Error::Range);b[20]=0;CHECK(parseBuffer(b)==Error::Range);}
        {auto b=good;b[29]=33;CHECK(parseBuffer(b)==Error::Range);b[29]=32;CHECK(parseBuffer(b)!=Error::None);}
        {auto b=good;b[30]=7;CHECK(parseBuffer(b)==Error::Text);}
        {auto b=good;std::fill(b.begin()+21,b.begin()+29,uint8_t(0));CHECK(parseBuffer(b)==Error::Range);}
        {auto b=encode(refused);b[20]=0;CHECK(parseBuffer(b)==Error::Range);b[20]=3;CHECK(parseBuffer(b)==Error::Range);b[20]=1;b[22]=1;CHECK(parseBuffer(b)==Error::Reserved);}
    }
    {   // The encoders refuse what the wire cannot carry.
        auto h=sampleHello();h.id=0;CHECK(throws([&]{encode(h);}));
        h=sampleHello();h.token="has space";CHECK(throws([&]{encode(h);}));h.token=std::string(33,'a');CHECK(throws([&]{encode(h);}));
        h=sampleHello();h.nickname="a\tb";CHECK(throws([&]{encode(h);}));h.nickname=std::string(33,'a');CHECK(throws([&]{encode(h);}));
        h=sampleHello();h.position[1]=std::nan("");CHECK(throws([&]{encode(h);}));h.position[1]=100000.5;CHECK(throws([&]{encode(h);}));
        h.havePosition=false;CHECK(!throws([&]{encode(h);}));
        Roster empty;CHECK(throws([&]{encode(empty);}));empty.events.assign(RosterEventsMax+1,{true,5,""});CHECK(throws([&]{encode(empty);}));
        Refused none;none.id=5;CHECK(throws([&]{encode(none);}));
    }
    {   // Damaged datagrams never take the parser outside the buffer, and what it accepts it can write again.
        uint64_t seed=0x9e3779b97f4a7c15ull;auto next=[&]{seed^=seed<<13;seed^=seed>>7;seed^=seed<<17;return seed;};
        unsigned accepted=0;
        for(unsigned round=0;round<40000;++round){
            auto b=samples[next()%samples.size()];
            for(unsigned k=next()%4;k;--k)b[next()%b.size()]=uint8_t(next());
            if(next()%5==0)b.resize(next()%(b.size()+1));
            std::vector<uint8_t> exact(b.begin(),b.end());   // its own allocation: a read past the end is a sanitizer finding
            Message m;if(parse(exact.data(),exact.size(),m)!=Error::None)continue;
            ++accepted;
            if(m.type==Type::Hello){Message again;CHECK(parseBuffer(encode(m.hello),again)==Error::None&&again.hello.nickname==m.hello.nickname&&again.hello.token==m.hello.token);}
            if(m.type==Type::Roster)CHECK(encode(m.roster)==exact);}
        CHECK(accepted>1000);
    }
}

int main(){
    wire();
    if(failures)return 1;
    std::puts("relay envelope tests passed");return 0;
}
