#pragma once
// MULE cargo identity, read only, build 13300582. Reuses enemies::Mule's locator UUID, never the local carrier id.
#include "cargo.h"
#include "enemies.h"
#include <functional>
#include <string>
namespace mod::mulecargo {
enum class FixAction { None, Report, Replace };
// Keep-out always wins, including a claimed round whose case is outside the feed radius.
inline FixAction fixAction(bool claimed,bool carried,bool authority,uint32_t local,uint32_t fixed){
#ifndef MUTANT_MULECARGO_FIX_CLAIMED
    if(claimed)return FixAction::None;
#else
    (void)claimed;
#endif
#ifndef MUTANT_MULECARGO_FIX_DETACHED
    if(!carried)return FixAction::None;
#else
    (void)carried;
#endif
    if(!fixed){
#ifndef MUTANT_MULECARGO_FIX_AUTHORITY
        if(!authority)return FixAction::None;
#else
        (void)authority;
#endif
        return FixAction::Report;}
#ifndef MUTANT_MULECARGO_FIX_SAME
    if(fixed==local)return FixAction::None;
#else
    (void)local;
#endif
    return FixAction::Replace;
}
// The game-thread replacement interface: validate the record handle and resolve the catalogue item before deleting
// through DeleteBaggage. The native binding is a stub until 2c47290's item/slot arguments and signature are known.
struct Replacement {
    std::string id;uint32_t index=0,carrier=0,hash=0;uint64_t handle=0;float amount=0;bool friendly=false;
};
struct Mule {
    enemies::Mule actor;
    uint32_t carrier=0x1fffff,name=0;
};
std::string uuid(const std::array<uint8_t,16>&);
std::vector<Mule> read(const discovery::Sampler&,const std::vector<enemies::Mule>&);
// Category 16 has no originating actor fields. Associate only a single downed MULE within 3 m; ambiguous drops stay local.
// All other origins require the carrier id, or a unique saved originating name (+fc) for a dropped category 4/5 record.
class Tracker {
public:
    void annotate(std::vector<cargo::Record>&,const std::vector<Mule>&,
                  const std::function<bool(const enemies::Mule&)>& authority);
private:
    std::map<uint64_t,std::string> seen_;
};
}
