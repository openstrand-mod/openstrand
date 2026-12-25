// A short press between two looks at the keyboard (keytaps.h): it counts once, a held key's repeats and a press told of late do not.
#include "../common/test_support.h"
#include "keytaps.h"
using namespace mod::keytaps;
int main(){
    constexpr unsigned Tab=0x09,Esc=0x1b;
    {   // pressed and let go while the game was held up: one press at the next look, none at the one after
        Queue q;Reader r;r.begin(q.take());CHECK(!r.down(Tab,false,1000));
        q.down(Tab,1100);q.up(Tab);r.begin(q.take());
        CHECK(r.down(Tab,false,1280)&&r.down(Tab,false,1280)&&!r.down(Esc,false,1280));   // asked twice in one look: the same press
        r.begin(q.take());CHECK(!r.down(Tab,false,1335));
        q.down(Tab,1400);q.up(Tab);r.begin(q.take());CHECK(r.down(Tab,false,1440));}      // and the next one again
    {   // a press the keyboard showed: the message about it counts for nothing, in time or late
        Queue q;Reader r;q.down(Tab,1990);r.begin(q.take());CHECK(r.down(Tab,true,2000));
        q.up(Tab);r.begin(q.take());CHECK(!r.down(Tab,false,2055));
        r.begin(q.take());CHECK(r.down(Tab,true,3000));r.begin(q.take());CHECK(!r.down(Tab,false,3055));
        q.down(Tab,2980);q.up(Tab);r.begin(q.take());CHECK(!r.down(Tab,false,3110));}
    {   // a held key repeats itself: one press
        Queue q;for(uint32_t t=0;t<3000;t+=(t?33:900))q.down(Tab,5000+t);
        CHECK(q.take().size()==1);q.up(Tab);q.down(Tab,8100);CHECK(q.take().size()==1);
        q.down(Tab,8200);CHECK(q.take().empty());q.down(Tab,8200+RepeatMs);CHECK(q.take().size()==1);}   // let go in another window: not lost for ever
    {   // the same press told twice, by a look apart
        Queue q;Reader r;q.down(Tab,100);q.up(Tab);r.begin(q.take());CHECK(r.down(Tab,false,150));
        r.begin({{uint8_t(Tab),100}});CHECK(!r.down(Tab,false,205));}
    {   // the machine's clock begins anew
        Queue q;Reader r;r.begin({});CHECK(r.down(Tab,true,0xffffff00u));q.down(Tab,0x20);q.up(Tab);r.begin(q.take());CHECK(r.down(Tab,false,0x60));}
    {   // no key, a number that is none, more than fit; forgotten at the start of a flight
        Queue q;q.down(0,1);q.down(0xff,1);q.down(4000,1);q.up(4000);CHECK(q.take().empty());
        for(unsigned k=1;k<=Most+20;++k)q.down(k,1);
        CHECK(q.take().size()==Most);q.down(Tab,2);q.clear();CHECK(q.take().empty());
        Reader r;CHECK(r.down(0xff,true,1)&&!r.down(0,false,1));
        told(Tab,true,7);told(Tab,false,8);CHECK(taken().size()==1&&taken().empty());told(Tab,true,9);forget();CHECK(taken().empty());}
    if(failures)return 1;
    std::puts("key taps: ok");return 0;}
