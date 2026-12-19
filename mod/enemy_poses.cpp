#include "enemy_poses.h"
#include "image.h"
#include "gamelayout.h"
#include "buildsel.h"
#include "codepins.h"
#include <cmath>
#include <cstring>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::enemyposes {
double heading(const std::array<float,9>& r){double h=std::atan2(double(r[3]),double(r[0]));return std::isfinite(h)?h:0;}
std::array<float,9> upright(double h){float c=float(std::cos(h)),s=float(std::sin(h));return {c,-s,0,s,c,0,0,0,1};}
bool movable(const discovery::Sampler& s,mod::ImageBase base,uint64_t actor){
    uint64_t vtable=0,slot=0;uint8_t live=0;
    if(!actor||(actor&7)||!s.read(actor,&vtable,8))return false;
#ifndef MUTANT_ENEMYPOS_VTABLE
    if(vtable!=base+game::DSMuleGameActor::Vtable)return false;
#endif
    if(!s.read(vtable+TeleportSlot,&slot,8)||slot!=base+TeleportFunction)return false;
#ifndef MUTANT_ENEMYPOS_LIVE
    if(!s.read(actor+game::GameActor::Live,&live,1)||!live)return false;
#endif
    return true;
}
// The override, the base teleport it calls, and that call's own call to the entity teleport, as in the pinned image. The
// Xbox app's build (docs/design/xbox.md) inlines the base teleport into the override (its third argument, unused in both
// builds, is gone): there the override's own call reaches the entity teleport, and its frame keeps rbx only.
std::string checkTeleport(const discovery::Sampler& s){
    static const codepins::Table mulePin={{"MULE teleport",TeleportFunction,{0x48,0x89,0x5c,0x24,0x20,0x57,0x48,0x81,0xec,0xa0,0x00,0x00,0x00,0x48,0x8b,0x05},
        {{"xbox",{0x40,0x53,0x48,0x81,0xec,0xa0,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1}}}}};
    static const codepins::Table basePin={{"actor teleport",BaseTeleport,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x01,0x48,0x8b,0xd9,0xff,0x50,0x10,0x83}}};
    static codepins::Once muleChecked,baseChecked;
    if(!muleChecked.verify(s,mulePin).empty())return "MULE teleport function differs";
    if(!baseChecked.verify(s,basePin).empty())return "actor teleport function differs";
#ifndef MUTANT_ENEMYPOS_XBOX_CALL
    const uint64_t muleCalls=buildsel::xbox(s)?EntityTeleport:BaseTeleport;
#else
    const uint64_t muleCalls=BaseTeleport;
#endif
    if(!codepins::direct(s,"MULE teleport call",MuleTeleportCall,0xe8,muleCalls).empty())return "MULE teleport does not call the actor teleport";
    if(!codepins::direct(s,"actor teleport call",BaseTeleportCall,0xe8,EntityTeleport).empty())return "actor teleport does not call the entity teleport";
    uint64_t slot=0;if(!s.read(s.base+game::DSMuleGameActor::Vtable+TeleportSlot,&slot,8)||slot!=s.base+TeleportFunction)return "MULE actor vtable differs";
    return {};
}
std::function<bool(uint64_t,const Place&)> nativeTeleport(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("native enemy position API requires Windows");
#else
    // The override, the base teleport it calls, and that call's own call to the entity teleport, as in the pinned image.
    if(auto why=checkTeleport(s);!why.empty())throw std::runtime_error(why);
    auto* sp=&s;
    return [sp](uint64_t actor,const Place& p)->bool{
        MEMORY_BASIC_INFORMATION mbi{};
        if(!actor||!VirtualQuery(reinterpret_cast<void*>(actor),&mbi,sizeof mbi)||mbi.State!=MEM_COMMIT)return false;
        if(!movable(*sp,sp->base,actor))return false;
        for(auto v:p.position)if(!std::isfinite(v)||std::fabs(v)>ds::EnemyPositionMax)return false;
        for(auto v:p.rotation)if(!std::isfinite(v)||std::fabs(v)>1.01f)return false;
        // WorldTransform: 3 doubles, 9 floats (0x3c bytes; the game copies 0x24 bytes of rotation).
        alignas(16) uint8_t transform[0x40]{};std::memcpy(transform,p.position.data(),24);std::memcpy(transform+0x18,p.rotation.data(),36);
        auto f=reinterpret_cast<void(*)(uint64_t,const uint8_t*,uint8_t)>(sp->base+TeleportFunction);
        f(actor,transform,1);
        return true;};
#endif
}
}
