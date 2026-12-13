#include "charwire.h"
#include "gear.h"
static_assert(mod::charwire::WireType==mod::gear::GearWireType,"the character event rides in the gear state");
namespace mod::charwire {
ds::CargoEvent encode(uint8_t id){
    ds::CargoEvent e;e.type=WireType;
    e.item=uint32_t(characters::findById(id)?id:characters::SamId)|Version<<8;
    e.ref=WireMark;
    return e;
}
bool isCharacter(const ds::CargoEvent& e){
#ifndef MUTANT_CHARWIRE_MARK_COLLIDES
    return e.type==WireType&&(e.ref>>32)==6;
#else
    return e.type==WireType&&(e.ref>>32)==5;   // the gear look's BB mark
#endif
}
std::optional<uint8_t> decode(const ds::CargoEvent& e){
    if(!isCharacter(e))return std::nullopt;
    if(e.ref&0xffffffffull)return std::nullopt;   // a later version's fields: not understood
#ifndef MUTANT_CHARWIRE_VERSION_ANY
    if(((e.item>>8)&0xff)!=Version||(e.item>>16))return std::nullopt;
#endif
    const uint8_t id=uint8_t(e.item);
#ifndef MUTANT_CHARWIRE_ID_RANGE
    if(!characters::findById(id))return std::nullopt;
#else
    if(!id)return std::nullopt;
#endif
    return id;
}
}
