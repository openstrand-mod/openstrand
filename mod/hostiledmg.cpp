#include "hostiledmg.h"
#include <cmath>
namespace mod::hostiledmg {
const char* levelName(Level l){return l==Level::Full?"full":l==Level::Job?"job":"stamina";}
std::optional<Level> levelOf(const std::string& s){
    if(s=="stamina")return Level::Stamina;
    if(s=="full")return Level::Full;
    if(s=="job")return Level::Job;
    return std::nullopt;}
Level of(Level rule,bool shoots){return rule==Level::Job?shoots?Level::Full:Level::Stamina:rule;}
bool covers(Level consent,Level server){
#ifdef MUTANT_HOSTILEDMG_CONSENT
    (void)consent;(void)server;return true;
#else
    return consent==Level::Full||server==Level::Stamina||consent==server;
#endif
}
float capAmount(float a,float cap){
    if(!std::isfinite(a)||a<=0)return 0;
    if(!std::isfinite(cap)||cap<=0)cap=AmountCap;
#ifdef MUTANT_HOSTILEDMG_CAP
    return a;
#else
    return a>cap?cap:a;
#endif
}
void samCentre(const double (&root)[3],double (&out)[3]){out[0]=root[0];out[1]=root[1];out[2]=root[2]+SamCentreUpM;}
bool hitIsSams(const double (&h)[3],const double (&c)[3]){
    double d=0;
    for(int i=0;i<3;++i){if(!std::isfinite(h[i])||!std::isfinite(c[i]))return false;d+=(h[i]-c[i])*(h[i]-c[i]);}
    return d<=SamRadiusM*SamRadiusM;}
std::optional<float> bloodAfter(float value,float maximum,float loss){
    if(!std::isfinite(value)||!std::isfinite(maximum)||!std::isfinite(loss)||!(maximum>0)||maximum>1e6f||!(value>0)||value>maximum||!(loss>0))return std::nullopt;
#ifndef MUTANT_HOSTILEDMG_BLOOD_FLOOR
    const float floor=BloodFloorShare*maximum;if(!(value>floor))return std::nullopt;
    const float v=value-loss;return v<floor?floor:v;
#else
    const float v=value-loss;return v>0.01f?v:0.01f;   // the mutant: no floor but the setter's own
#endif
}
float Budget::take(double now,float amount,float limit){
    if(!(amount>0))return 0;
    if(!std::isfinite(limit)||limit<=0)limit=BudgetPerWindow;
    if(now<start_||now-start_>=BudgetWindowMs){start_=now;used_=0;}
#ifdef MUTANT_HOSTILEDMG_BUDGET
    return amount;
#else
    const float room=limit-used_;if(room<=0)return 0;
    const float got=amount>room?room:amount;used_+=got;return got;
#endif
}
Out decide(const In& in,Budget& b,double now){
    Out o;
#ifdef MUTANT_HOSTILEDMG_REPLAY_KEPT
    if(!in.replay||!in.onSam){o.why="not a replay on our Sam";return o;}
#else
    if(!in.replay){o.why="the game's own damage";return o;}
    if(!in.onSam){o.verdict=Verdict::drop;o.reason=ReasonNotSam;o.why="a replay that is not at our Sam";return o;}
#endif
    o.verdict=Verdict::drop;
#ifndef MUTANT_HOSTILEDMG_OFF
    if(!in.hostileOn){o.reason=ReasonOff;o.why="hostile mode is off";return o;}
    if(!in.facts.optedIn){o.reason=ReasonOff;o.why="hostile mode is off here";return o;}
#endif
#ifndef MUTANT_HOSTILEDMG_LEVEL
    if(in.facts.level!=Level::Full){o.reason=ReasonLevel;o.why="hostile damage is stamina only here";return o;}
#endif
    if(!in.facts.hostileRun){o.reason=ReasonRun;o.why="not in a hostile race";return o;}
    if(!in.facts.running){o.reason=ReasonRun;o.why="the run is not under way";return o;}
    if(!in.facts.inWorld){o.reason=ReasonRun;o.why="not in the world";return o;}
    if(in.facts.down){o.reason=ReasonRun;o.why="down or caught";return o;}
#ifndef MUTANT_HOSTILEDMG_SAFE_ZONE
    if(in.facts.safeZone){o.reason=ReasonRun;o.why="in the start or finish zone";return o;}
#endif
    // An amount the message does not carry (0, negative or not a number: the damage may be worked out later by the handler): the hit is
    // not ours to size, so the game's own amount stands, and it takes one tenth of the hit cap from the budget so that gunfire stays bounded.
    if(!std::isfinite(in.amount)||!(in.amount>0)){
#ifndef MUTANT_HOSTILEDMG_NO_AMOUNT
        float cap=in.facts.hitCap;if(!std::isfinite(cap)||cap<=0)cap=AmountCap;
        // hostile_round_blood: this much blood on top of the game's own effect, within the cap and the budget; 0: the game's own effect only
#ifndef MUTANT_HOSTILEDMG_ROUND_BLOOD
        const float rb=std::isfinite(in.facts.roundBlood)&&in.facts.roundBlood>0?(in.facts.roundBlood>cap?cap:in.facts.roundBlood):0;
#else
        const float rb=std::isfinite(in.facts.roundBlood)&&in.facts.roundBlood>0?in.facts.roundBlood:0;   // the mutant: no cap
#endif
        if(rb>0){const float got=b.take(now,rb,in.facts.budget);
            if(got>0){o.verdict=Verdict::keep;o.blood=got;o.reason=ReasonNoAmount;o.why="lands (the game's own amount, and blood)";return o;}
            o.reason=ReasonBudget;o.why="nothing left in the budget";return o;}
        if(b.take(now,cap/10,in.facts.budget)>0){o.verdict=Verdict::keep;o.reason=ReasonNoAmount;o.why="lands (the game's own amount)";return o;}
        o.reason=ReasonBudget;o.why="nothing left in the budget";return o;
#endif
    }
    #ifndef MUTANT_HOSTILEDMG_SETTINGS
    const float a=b.take(now,capAmount(in.amount,in.facts.hitCap),in.facts.budget);
#else
    const float a=b.take(now,capAmount(in.amount));   // the mutant: the server's caps are ignored
#endif
    if(!(a>0)){o.reason=ReasonBudget;o.why="nothing left in the budget";return o;}
    o.verdict=Verdict::cap;o.amount=a;o.why="lands";return o;}
uint32_t tackleSlot(bool npc,bool mule){return npc&&mule?SlotTackleMule:SlotTacklePlayer;}
uint16_t tackleAttack(uint32_t slot){return slot==SlotTackleMule?AttackTackleMule:slot==SlotTacklePlayer?AttackTacklePlayer:uint16_t(0);}
bool tackleAttackIs(uint16_t a){return a==AttackTackleMule||a==AttackTacklePlayer;}
}
