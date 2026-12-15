#include "catcherattack.h"
#include <cmath>
#include <cstring>
namespace mod::catcherattack {
std::vector<size_t> attackRecords(const std::vector<std::string>& names){
    std::vector<size_t> out;
    for(size_t i=0;i<names.size();++i)for(const char* a:AttackNames)if(names[i]==a){out.push_back(i);break;}
    return out;
}
bool attacking(const uint8_t* records,size_t count,const std::vector<size_t>& at){
    if(!records)return false;
    for(size_t i:at){
        if(i>=count)continue;
        const uint8_t* r=records+i*RecordBytes;
        const uint8_t kind=r[KindAt];
#ifndef MUTANT_CATCHERATTACK_BOOLS_ONLY
        if(kind==1){float f=0;std::memcpy(&f,r+ValueAt,4);if(std::isfinite(f)&&f!=0)return true;continue;}
#endif
        if(kind==0&&r[ValueAt]!=0)return true;
    }
    return false;
}
void Engage::see(double distance,uint64_t now){
    if(!(distance>=0)){last_=-1;engaged_=false;return;}
#ifndef MUTANT_CATCHERATTACK_NO_CLOSE
    bool e=distance<CloseM;
#else
    bool e=false;
#endif
#ifndef MUTANT_CATCHERATTACK_NO_CHARGE
    if(last_>=0&&now>=lastAt_+ChargeSpanMinMs){
        const double speed=(last_-distance)*1000.0/double(now-lastAt_);
        if(distance<ChargeFromM&&speed>ChargeMps)e=true;}
#endif
    if(last_<0||now>=lastAt_+ChargeSpanMinMs){last_=distance;lastAt_=now;}
    engaged_=e;
}
void Lock::see(bool attackingNow,uint64_t now){if(attackingNow){seen_=now;ever_=true;}}
bool Lock::locked(uint64_t now) const {
#ifndef MUTANT_CATCHERATTACK_NO_TAIL
    return ever_&&now>=seen_&&now-seen_<TailMs;
#else
    return ever_&&now==seen_;
#endif
}
}
