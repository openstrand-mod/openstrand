#pragma once
#include "image.h"
// One detour on our Sam's MsgDamage handler (DSPlayerEntity vtable, function 0x271BC00; from Stranded Together's
// sam_damage.cpp, same game build). The handler takes (sam, message); the DamageInfo at message+0x20 holds +0x28 the attack
// reference, +0x40 the context (its +0x68 minus 0x20 is the attacker), +0x78 the amount and +0x80 the hit point (three doubles).
// Observers see every message; filters may drop one (message+8 = 1, what the handler does itself for a message its damage
// component refuses). The game then never sees it. No exception handling is needed or available (MinGW): the view is read
// with the fault-safe copy and a filter works on that copy only.
//
// Pure: View reading over any reader, the pins and the detour's spec. Windows only: install, hook.
#include "gamelayout.h"
#include "codepatch.h"
#include "detour.h"
#include <cstdint>
#include <functional>
#include <string>
namespace mod::samdamage {
using Reader=std::function<bool(uint64_t,void*,size_t)>;
struct View {
    uint64_t sam=0,msg=0,ref=0,ctx=0,attacker=0;float amount=0;double hit[3]={0,0,0};bool readable=false;
};
constexpr uint64_t DamageInfo=0x20,OffRef=0x28,OffCtx=0x40,OffAmount=0x78,OffHit=0x80,CtxAttacker=0x68,AttackerBias=0x20,OffHandled=8;
View read(const Reader&,uint64_t sam,uint64_t msg);   // a non-finite amount or hit point reads as 0 and readable=false
enum class Verdict : uint8_t { keep, drop };
// A filter's answer: drop the message, or keep it, with `amount` (0 or more) written over the message's amount first (-1: untouched).
struct Result {Verdict verdict=Verdict::keep;float amount=-1;};
using Observer=void (*)(const View&);
using Filter=Result (*)(const View&);
constexpr unsigned Max=4;
extern const detour::Spec Site;                       // 0x271BC00, 13 bytes, R11_13
constexpr uint64_t Handler=0x271BC00,HandlerVtable=game::DSPlayerEntity::Vtable;
// ---- Windows ------------------------------------------------------------------------------------------------------------------
bool install(mod::ImageBase base,std::string& why);          // idempotent; false and why when the pin or the patch is refused
bool installed();
bool uninstall(std::string& why);                      // the jump back; the caller waits for wrapguard::drained
bool observe(Observer);
bool filter(Filter,const char* name);
unsigned dropped(unsigned filterIndex);
unsigned seen();
}
