// One machine that changes (changer.h).
#include "changer.h"
#include <cstdio>
#include "../common/test_support.h"
using namespace mod;using changer::Shape;
int main(){
    changer::Changer c;changer::Has all{machine::Jets|machine::Wings|machine::Hover,3.5};
    CHECK(c.shape()==Shape::Road&&c.parts(all)==machine::Jets&&c.wheels()==1);
    CHECK(c.next(all,false)&&c.shape()==Shape::Climber&&c.parts(all)==machine::Jets);c.step(.2,all);CHECK(c.wheels()>1.3&&c.wheels()<2.2);for(int i=0;i<60;++i)c.step(1./30,all);CHECK(c.wheels()==3.5);
    CHECK(c.next(all,false)&&c.shape()==Shape::Hover&&c.parts(all)==(machine::Jets|machine::Hover));for(int i=0;i<60;++i)c.step(1./30,all);CHECK(c.wheels()==1);
    CHECK(c.next(all,false)&&c.shape()==Shape::Wings&&(c.parts(all)&machine::Wings));CHECK(c.next(all,true)&&c.shape()==Shape::Hover&&c.next(all,true)&&c.shape()==Shape::Wings);CHECK(c.next(all,false)&&c.shape()==Shape::Road);
    // Only what it has: wings alone go on and off; nothing at all is nothing to change to, and in the air wings stay.
    changer::Has wings{machine::Wings,1};c.reset();CHECK(c.next(wings,false)&&c.shape()==Shape::Wings&&!c.next(wings,true)&&c.shape()==Shape::Wings&&c.next(wings,false)&&c.shape()==Shape::Road);
    changer::Has none;CHECK(!c.next(none,false)&&c.parts(none)==0);changer::Has small{0,.5};CHECK(c.next(small,false)&&c.shape()==Shape::Climber);for(int i=0;i<60;++i)c.step(1./30,small);CHECK(c.wheels()==.5);
    if(!failures)std::puts("changer tests passed");
    return failures?1:0;
}
