#include "drivewire.h"
#include "../common/test_support.h"
#include <cmath>
using namespace mod::drivewire;
int main(){
    Frame f;f.kind=2;f.clock=0xA1B2C3D4u;f.inputs=mod::drivefollow::idleInputs();f.inputs.bytes[4]=0;f.haveBody=true;f.vel={1.5f,-2.f,0.25f};f.ang={0.f,0.f,-0.5f};
    auto b=encode(f);CHECK(b.size()==Size&&b[0]==2&&b[1]==2&&b[2]==3&&b[3]==0&&b[80]==0&&b[81]==10&&b[82]==0&&b[83]==0);
    auto d=decode(b.data(),b.size());
    CHECK(d&&d->kind==2&&d->clock==f.clock&&d->inputs.valid&&d->inputs.bytes==f.inputs.bytes&&d->haveBody&&d->vel==f.vel&&d->ang==f.ang);
    CHECK(encode(*d)==b);
    {Frame g=f;g.haveBody=false;auto c=encode(g);auto e=decode(c.data(),c.size());CHECK(e&&!e->haveBody&&e->inputs.valid);}
    {Frame g=f;g.inputs.valid=false;auto c=encode(g);auto e=decode(c.data(),c.size());CHECK(e&&!e->inputs.valid&&e->haveBody);}
    CHECK(!decode(b.data(),b.size()-1)&&!decode(nullptr,Size));
    {auto c=b;c.push_back(0);CHECK(!decode(c.data(),c.size()));}       // another size
    {auto c=b;c[0]=1;CHECK(!decode(c.data(),c.size()));}               // another version
    {auto c=b;c[1]=0;CHECK(!decode(c.data(),c.size()));c[1]=3;CHECK(!decode(c.data(),c.size()));}
    {auto c=b;c[3]=1;CHECK(!decode(c.data(),c.size()));}
    {auto c=b;c[2]=4;CHECK(!decode(c.data(),c.size()));}
    {auto c=b;float big=1501;std::memcpy(&c[56],&big,4);CHECK(!decode(c.data(),c.size()));}
    {auto c=b;float nan=std::nanf("");std::memcpy(&c[68],&nan,4);CHECK(!decode(c.data(),c.size()));}
    {auto c=b;float turn=101;std::memcpy(&c[76],&turn,4);CHECK(!decode(c.data(),c.size()));}
    {Frame g=f;g.vel={420,0,90};g.extra.parts=1;auto c=encode(g);auto e=decode(c.data(),c.size());CHECK(e&&e->vel==g.vel);   // jets have no top speed
     g.extra=Extra();c=encode(g);CHECK(!decode(c.data(),c.size()));g.vel={100,100,100};c=encode(g);CHECK(!decode(c.data(),c.size()));g.vel={90,60,90};c=encode(g);CHECK(decode(c.data(),c.size()).has_value());}   // without them its copy is driven here, and nothing of the game is as fast
    {Frame g=f;g.extra={5,35,10,1,.4};auto c=encode(g);auto e=decode(c.data(),c.size());CHECK(e&&e->extra==g.extra&&!e->extra.plain()&&d->extra.plain());}
    {Frame g=f;g.extra={255,255,255,7,-1};auto c=encode(g);auto e=decode(c.data(),c.size());CHECK(e&&e->extra.parts==7&&e->extra.wheels==80&&e->extra.wagons==20&&e->extra.wings==1&&e->extra.flame==0);}
    {auto c=b;c[80]=8;CHECK(!decode(c.data(),c.size()));c[80]=0;c[81]=4;CHECK(!decode(c.data(),c.size()));c[81]=81;CHECK(!decode(c.data(),c.size()));c[81]=10;c[82]=21;CHECK(!decode(c.data(),c.size()));}
    {auto c=b;c[8+47]=1;CHECK(!decode(c.data(),c.size()));}            // the last input byte must be clear
    {auto c=b;float big=9;std::memcpy(&c[8],&big,4);CHECK(!decode(c.data(),c.size()));}   // an input float outside -4..4
    {Frame g=f;g.kind=0;bool threw=false;try{encode(g);}catch(const std::exception&){threw=true;}CHECK(threw);}
    {Frame g=f;g.vel[0]=INFINITY;bool threw=false;try{encode(g);}catch(const std::exception&){threw=true;}CHECK(threw);}
    return failures?1:(std::puts("drivewire_test: ok"),0);
}
