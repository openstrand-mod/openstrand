#include "enemyattack.h"
#include <cmath>
#include <cstring>
namespace mod::enemyattack {
std::vector<size_t> attackRecords(const std::vector<std::string>& names,Set set){
    std::vector<size_t> out;
    auto find=[&](const auto& list){for(size_t i=0;i<names.size();++i)for(const char* a:list)if(names[i]==a){out.push_back(i);break;}};
#ifndef MUTANT_ENEMYATTACK_STORY_AS_BT
    if(set==Set::StoryCatcher)find(StoryAttackNames);else if(set==Set::Human)find(HumanAttackNames);else if(set==Set::Cliff)find(CliffAttackNames);else if(set==Set::Titan)find(TitanAttackNames);else if(set==Set::Higgs)find(HiggsAttackNames);else find(AttackNames);
#else
    if(set==Set::Human)find(HumanAttackNames);else find(AttackNames);
#endif
    return out;
}
bool attacking(const uint8_t* records,size_t count,const std::vector<size_t>& at){return attackingBy(records,count,at)>=0;}
int attackingBy(const uint8_t* records,size_t count,const std::vector<size_t>& at){
    if(!records)return -1;
    for(size_t k=0;k<at.size();++k){const size_t i=at[k];
        if(i>=count)continue;
        const uint8_t* r=records+i*RecordBytes;
        const uint8_t kind=r[KindAt];
#ifndef MUTANT_ENEMYATTACK_BOOLS_ONLY
        if(kind==1){float f=0;std::memcpy(&f,r+ValueAt,4);if(std::isfinite(f)&&f!=0)return int(k);continue;}
#endif
        if(kind==0&&r[ValueAt]!=0)return int(k);
    }
    return -1;
}
void Engage::see(double distance,uint64_t now){
    if(!(distance>=0)){last_=-1;engaged_=false;return;}
#ifndef MUTANT_ENEMYATTACK_NO_CLOSE
    bool e=distance<CloseM;
#else
    bool e=false;
#endif
#ifndef MUTANT_ENEMYATTACK_NO_CHARGE
    if(last_>=0&&now>=lastAt_+ChargeSpanMinMs){
        const double speed=(last_-distance)*1000.0/double(now-lastAt_);
        if(distance<ChargeFromM&&speed>ChargeMps)e=true;}
#endif
    if(last_<0||now>=lastAt_+ChargeSpanMinMs){last_=distance;lastAt_=now;}
    engaged_=e;
}
void Lock::see(bool attackingNow,uint64_t now){
#ifndef MUTANT_ENEMYATTACK_NO_CAP
    if(capped_&&ever_&&now>=since_+MaxHoldMs){ever_=false;openUntil_=now+ReleaseMs;}   // held long enough: open a while
#endif
    if(ever_&&now>=seen_+TailMs)ever_=false;
    if(attackingNow&&now>=openUntil_){if(!ever_)since_=now;seen_=now;ever_=true;}
}
bool Lock::locked(uint64_t now) const {
#ifndef MUTANT_ENEMYATTACK_NO_TAIL
    bool l=ever_&&now>=seen_&&now-seen_<TailMs;
#else
    bool l=ever_&&now==seen_;
#endif
#ifndef MUTANT_ENEMYATTACK_NO_CAP
    if(capped_&&l&&now>=since_+MaxHoldMs)l=false;
#endif
    return l;
}
}
