#include "joinerask.h"
namespace mod::joinerask {
std::string title(const caseledger::Core::Question& q,uint64_t now){
    const uint64_t left=q.deadline>now?(q.deadline-now+999)/1000:0;
    return "You joined with a copy of the host's cargo ("+std::to_string(q.have)+(q.have==1?" item":" items")+"). What should happen to it? ("+std::to_string(left)+" s)";
}
std::vector<std::string> rows(const caseledger::Core::Question& q){
    auto n=[](unsigned c){return c?std::to_string(c)+" put aside, kept safe":std::string("nothing to put aside");};
    return {"Story cargo only ("+n(q.order)+")","Remove copies of the host's cargo ("+n(q.merge)+")","Keep it"};
}
std::vector<storydialog::Want> Asker::wants(const caseledger::Core::Question& q,uint64_t now){
    std::vector<storydialog::Want> out;
    if(!q.active)return out;
    if(laterId_==q.id&&now<laterUntil_)return out;
    storydialog::Want w;w.id="joiner:ask:"+std::to_string(q.id);w.title=title(q,now);w.rows=rows(q);w.deadline=q.deadline;w.priority=3;
    out.push_back(std::move(w));return out;
}
std::string Asker::answered(const storydialog::Result& r,uint64_t now){
    if(!ours(r.id))return {};
    using storydialog::Outcome;
    if(r.outcome==Outcome::Timeout)return "timeout";
#ifndef MUTANT_JOINERASK_ROWS
    if(r.outcome==Outcome::Row){if(r.row==0)return "order";if(r.row==1)return "merge";if(r.row==2)return "host";return {};}
#else
    if(r.outcome==Outcome::Row){if(r.row==0)return "host";if(r.row==1)return "merge";if(r.row==2)return "order";return {};}
#endif
    laterId_=std::stoull(r.id.substr(11));laterUntil_=now+LaterMs;   // put off (Esc, or something else closed it)
    return {};
}
}
