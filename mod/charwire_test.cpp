// The character pick on the wire (charwire.h): the round trip for every id of the table, every malformed form ignored, the mark
// that never collides with another event of the gear state, and the gear receiver that never takes the event for a piece of gear.
#include "charwire.h"
#include "gear.h"
#include "looks.h"
#include "held.h"
#include "gearlook.h"
#include <cstdio>
#include "../common/test_support.h"
using namespace mod;
namespace {
void roundTrip(){
    for(size_t i=0;i<characters::count();++i){
        const auto id=characters::at(i).id;
        auto e=charwire::encode(id);
        CHECK(e.type==gear::GearWireType&&e.ref==(6ull<<32)&&e.item==(uint32_t(id)|1u<<8));
        CHECK(charwire::isCharacter(e));
        auto back=charwire::decode(e);
        CHECK(back&&*back==id);
    }
    CHECK(characters::count()==86);
    // An id outside the table goes out as Sam's.
    for(uint8_t id:{uint8_t(0),uint8_t(87),uint8_t(255)}){auto back=charwire::decode(charwire::encode(id));CHECK(back&&*back==characters::SamId);}
    // The bytes the other versions of the mod read: type 7, id in the low byte, version 1 above it, the mark in the high word.
    auto fragile=charwire::encode(3);CHECK(fragile.item==0x103&&fragile.ref==0x600000000ull);
}
void malformed(){
    auto good=charwire::encode(3);
    {auto e=good;e.ref=5ull<<32;CHECK(!charwire::decode(e)&&!charwire::isCharacter(e));}       // another mark
    {auto e=good;e.ref=7ull<<32;CHECK(!charwire::decode(e));}
    {auto e=good;e.ref=0;CHECK(!charwire::decode(e));}                                         // a piece of gear
    {auto e=good;e.ref|=1;CHECK(!charwire::decode(e));}                                        // a later version's fields in the ref
    {auto e=good;e.item=3|2u<<8;CHECK(!charwire::decode(e));}                                  // version 2
    {auto e=good;e.item=3;CHECK(!charwire::decode(e));}                                        // no version
    {auto e=good;e.item=3|0x101u<<8;CHECK(!charwire::decode(e));}                              // version bits beyond the byte
    {auto e=good;e.item=3|1u<<16;CHECK(!charwire::decode(e));}
    {auto e=good;e.item=0|1u<<8;CHECK(!charwire::decode(e));}                                  // id 0
    {auto e=good;e.item=87|1u<<8;CHECK(!charwire::decode(e));}                                 // one past the table
    {auto e=good;e.item=255|1u<<8;CHECK(!charwire::decode(e));}
    {auto e=good;e.type=6;CHECK(!charwire::decode(e)&&!charwire::isCharacter(e));}             // another state's event
}
// The mark is its own: no other event of the gear state carries it, and the other receivers do not take this one.
void marks(){
    looks::Looks l;l.suit=3;
    held::Held h;
    CHECK(!charwire::isCharacter(looks::encode(l)));
    CHECK(!charwire::isCharacter(held::encode(h)));
    CHECK(looks::isLooks(looks::encode(l))&&!looks::isLooks(charwire::encode(3))&&!held::isHeld(charwire::encode(3)));
    CHECK(!looks::decode(charwire::encode(3))&&!held::decode(charwire::encode(3)));
    for(uint8_t mark=1;mark<=12;++mark){ds::CargoEvent e=charwire::encode(3);e.ref=uint64_t(mark)<<32;CHECK(charwire::isCharacter(e)==(mark==6));CHECK(int(charwire::isCharacter(e))+int(gearlook::isEvent(e))+int(looks::isLooks(e))+int(held::isHeld(e))==(mark<=9));}   // looks 1, held 2, gear looks 3..5 and 7..9: each mark is one reader's
    gearlook::Looks gl;gearlook::Piece p;p.index=0;p.variations={1};gl.pieces={p};gl.bb=gearlook::Bb{40,gearlook::FlagPod};
    for(auto& e:gearlook::encode(gl,10))CHECK(!charwire::isCharacter(e)&&gearlook::isEvent(e));
    CHECK(!gearlook::isEvent(charwire::encode(3)));
}
// The gear receiver (which an old client runs over the whole blob) does not take the event as a piece of gear, and the set that follows
// is still whole at its last event.
void notGear(){
    gear::WornReceiver r;
    CHECK(!r.feed(charwire::encode(3)));
    auto set=gear::encode(gear::WornSet{{gear::helperHash("HLP_Backpack"),0},{gear::helperHash("HLP_Head"),1}},1);
    CHECK(set.size()==2);
    std::optional<gear::WornSet> got;
    for(size_t i=0;i<set.size();++i){auto w=r.feed(set[i]);if(i+1<set.size())CHECK(!w);else got=w;}
    CHECK(got&&got->size()==2);
    // In the middle of a set the character event starts the set over (a blob is one sender output: it never arrives like that).
    gear::WornReceiver s;CHECK(!s.feed(set[0]));CHECK(!s.feed(charwire::encode(3)));CHECK(!s.feed(set[1]));
    // An empty set ("nothing worn") is still one event that completes by itself behind the character event.
    gear::WornReceiver t;CHECK(!t.feed(charwire::encode(2)));auto none=gear::encode(gear::WornSet{},1);CHECK(none.size()==1);auto done=t.feed(none[0]);CHECK(done&&done->empty());
}
}
int main(){
    roundTrip();malformed();marks();notGear();
    if(failures){std::fprintf(stderr,"charwire: %u checks failed\n",failures);return 1;}
    std::puts("charwire: round trip of every id, malformed forms, marks, the gear receiver passed");
    return 0;
}
