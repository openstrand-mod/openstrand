#include "hostiledmg.h"
#include <cmath>
namespace mod::hostiledmg {
float capAmount(float a){
    if(!std::isfinite(a)||a<=0)return 0;
#ifdef MUTANT_HOSTILEDMG_CAP
    return a;
#else
    return a>AmountCap?AmountCap:a;
#endif
}
void samCentre(const double (&root)[3],double (&out)[3]){out[0]=root[0];out[1]=root[1];out[2]=root[2]+SamCentreUpM;}
bool hitIsSams(const double (&h)[3],const double (&c)[3]){
    double d=0;
    for(int i=0;i<3;++i){if(!std::isfinite(h[i])||!std::isfinite(c[i]))return false;d+=(h[i]-c[i])*(h[i]-c[i]);}
    return d<=SamRadiusM*SamRadiusM;}
float Budget::take(double now,float amount){
    if(!(amount>0))return 0;
    if(now<start_||now-start_>=BudgetWindowMs){start_=now;used_=0;}
#ifdef MUTANT_HOSTILEDMG_BUDGET
    return amount;
#else
    const float room=BudgetPerWindow-used_;if(room<=0)return 0;
    const float got=amount>room?room:amount;used_+=got;return got;
#endif
}
Out decide(const In& in,Budget& b,double now){
    Out o;
#ifdef MUTANT_HOSTILEDMG_REPLAY_KEPT
    if(!in.replay||!in.onSam){o.why="not a replay on our Sam";return o;}
#else
    if(!in.replay){o.why="the game's own damage";return o;}
    if(!in.onSam){o.verdict=Verdict::drop;o.why="a replay that is not at our Sam";return o;}
#endif
    o.verdict=Verdict::drop;
#ifndef MUTANT_HOSTILEDMG_OFF
    if(!in.hostileOn){o.why="hostile mode is off";return o;}
    if(!in.facts.optedIn){o.why="hostile mode is off here";return o;}
#endif
    if(!in.facts.hostileRun){o.why="not in a hostile race";return o;}
    if(!in.facts.running){o.why="the run is not under way";return o;}
    if(!in.facts.inWorld){o.why="not in the world";return o;}
    if(in.facts.down){o.why="down or caught";return o;}
#ifndef MUTANT_HOSTILEDMG_SAFE_ZONE
    if(in.facts.safeZone){o.why="in the start or finish zone";return o;}
#endif
    const float a=b.take(now,capAmount(in.amount));
    if(!(a>0)){o.why="nothing left in the budget";return o;}
    o.verdict=Verdict::cap;o.amount=a;o.why="lands";return o;}
uint32_t tackleSlot(bool npc,bool mule){return npc&&mule?SlotTackleMule:SlotTacklePlayer;}
uint16_t tackleAttack(uint32_t slot){return slot==SlotTackleMule?AttackTackleMule:slot==SlotTacklePlayer?AttackTacklePlayer:uint16_t(0);}
bool tackleAttackIs(uint16_t a){return a==AttackTackleMule||a==AttackTacklePlayer;}
}
