#include "comeback.h"
#include "../common/test_support.h"
using namespace mod::comeback;namespace g=mod::godmode;
int main(){
    Back b;Seen s;s.match=true;s.seconds=8;s.start={100,0,10};s.at={50,0,10};g::Porter p;p.params=7;p.blood=80;p.full=100;p.flags=1;
    auto tick=[&](uint64_t now){s.porter=p;auto r=b.step(s,now);if(r.word)p.flags=*r.word;if(r.fill)p.blood=p.full;if(r.move)s.at=*r.move;return r;};
    auto r=tick(1000);CHECK(p.flags==(1u|g::NeverDead)&&!r.out&&!b.left(1000));
    r=tick(1100);CHECK(!r.word);p.flags=1;tick(1200);CHECK(p.flags&g::NeverDead);          // cleared by the game: set again
    p.blood=0;r=tick(1300);CHECK(!r.out&&!r.fill);                                         // a real death is the game's
    // Knocked out: at the start at once, whole, unhurt, kept there, then free with only NEVER_DEAD.
    p.blood=1;r=tick(2000);CHECK(r.out&&r.fill&&r.move&&s.at==s.start&&(p.flags&g::Held)==g::Held&&b.left(2000)==8);
    r=tick(2100);CHECK(!r.out&&!r.move);s.at={90,0,10};r=tick(2500);CHECK(!r.move);r=tick(3100);CHECK(r.move&&s.at==s.start);
    CHECK(b.left(9000)==1);r=tick(10000);CHECK(r.back&&!b.left(10000)&&p.flags==(1u|g::NeverDead)&&b.outs==1);
    // The match over: only what it added goes; a flag that was there before stays.
    s.match=false;r=tick(10100);CHECK(p.flags==1&&!b.holds());r=tick(10200);CHECK(!r.word);
    s.match=true;p.flags=g::NeverDead|g::NoDamage;tick(11000);p.blood=1;tick(11100);CHECK((p.flags&g::Held)==g::Held);
    s.match=false;tick(11200);CHECK(p.flags==(g::NeverDead|g::NoDamage));                   // over while he was out
    // A start far away: back where he stood a few seconds before. A load: nothing written, all forgotten.
    s.match=true;p.flags=0;p.blood=90;s.start={5000,0,0};s.at={10,0,0};tick(20000);s.at={20,0,0};tick(24000);s.at={30,0,0};p.blood=1;r=tick(25000);CHECK(r.move&&s.at[0]==10);
    s.gone=true;r=tick(25100);CHECK(!r.word&&!b.left(25100)&&!b.holds());s.gone=false;
    s.porter.reset();CHECK(!b.step(s,25200).word);
    if(!failures)std::puts("comeback: held in a match, out at the floor, back at the start, everything given back");
    return failures?1:0;
}
