#include "joinerask.h"
namespace mod::joinerask {
// The number is what he decides about: the cargo of orders the group shares is not among it.
std::string title(const caseledger::Core::Question& q,uint64_t now){
    const uint64_t left=q.deadline>now?(q.deadline-now+999)/1000:0;
    return "You joined with a copy of another player's cargo ("+std::to_string(q.order)+(q.order==1?" item":" items")+"). Keep it, or put it aside? What is put aside is kept safe. ("+std::to_string(left)+" s)";
}
std::vector<std::string> rows(const caseledger::Core::Question& q){
    std::vector<std::string> out{"Put it aside ("+std::to_string(q.order)+")"};
#ifndef MUTANT_JOINERASK_IDLE_ROW
    if(q.merge)
#endif
        out.push_back("Only what they carry ("+std::to_string(q.merge)+")");   // nothing of it is with the others: no such button
    out.push_back("Keep it");return out;
}
std::vector<storydialog::Want> Asker::wants(const caseledger::Core::Question& q,uint64_t now){
    std::vector<storydialog::Want> out;
    if(!q.active)return out;
    if(laterId_==q.id&&now<laterUntil_)return out;
    storydialog::Want w;w.id="joiner:ask:"+std::to_string(q.id);w.title=title(q,now);w.rows=rows(q);w.deadline=q.deadline;w.priority=3;
    rows_=w.rows.size();
    out.push_back(std::move(w));return out;
}
std::string Asker::answered(const storydialog::Result& r,uint64_t now){
    if(!ours(r.id))return {};
    using storydialog::Outcome;
#ifndef MUTANT_JOINERASK_TWICE
    laterId_=std::stoull(r.id.substr(11));laterUntil_=now+LaterMs;   // answered: not asked again while the server has not said so yet (or put off: Esc, or something else closed it)
#endif
    if(r.outcome==Outcome::Timeout)return "timeout";
#ifndef MUTANT_JOINERASK_ROWS
    if(r.outcome==Outcome::Row){
        const int keep=int(rows_)-1;
        if(r.row==0)return "order";if(r.row==keep)return "host";if(r.row==1&&keep==2)return "merge";
        return {};}
#else
    if(r.outcome==Outcome::Row){if(r.row==0)return "host";if(r.row==1)return "merge";if(r.row==2)return "order";return {};}
#endif
    return {};
}
}
