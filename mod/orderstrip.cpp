#include "orderstrip.h"
namespace mod::orderstrip {
bool broke(const Seen& before,const Seen& after){
#ifndef MUTANT_ORDERSTRIP_ENDED
    if(ended(after))return false;
#endif
#ifndef MUTANT_ORDERSTRIP_UNREAD
    if(!after.read)return false;   // not in the table now (a load): nothing to say
#endif
#ifndef MUTANT_ORDERSTRIP_BEFORE
    if(!running(before))return false;
#endif
    return !running(after);
}
std::string describe(const Seen& s){return s.read?"state "+std::to_string(s.state)+" result "+std::to_string(s.result):std::string("not in the table");}
void Guard::deleted(uint64_t mission,const Seen& before,double nowMs){
    if(!mission)return;
#ifndef MUTANT_ORDERSTRIP_KEEP_FIRST
    if(pending_.count(mission))return;   // one check per order: the look before the first delete counts
#endif
    pending_[mission]={before,nowMs+CheckMs};
}
Guard::Result Guard::settle(uint64_t mission,const Seen& before,const Seen& after,double){
    ++checked_;
    Result r;r.mission=mission;r.before=before;r.after=after;r.broke=broke(before,after);
    const std::string name="order "+std::to_string(mission);
    if(r.broke){
        ++broken_;
#ifndef MUTANT_ORDERSTRIP_NO_BLOCK
        blocked_.insert(mission);
#endif
        r.line=name+" BROKE after the delete of one of its cases ("+describe(before)+" -> "+describe(after)+"): no more of its cases are deleted in this world";
    }else r.line=name+" after the delete of one of its cases: "+describe(before)+" -> "+describe(after)+(ended(after)?" (finished or failed)":"")+": fine";
    return r;
}
}
