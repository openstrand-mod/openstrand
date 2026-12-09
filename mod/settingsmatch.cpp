#include "settingsmatch.h"
#include "../world/orderflags.h"
namespace mod::settingsmatch {
groupevents::Event toEvent(int64_t id,int64_t value){groupevents::Event e;e.kind="setting";e.key=id;e.value=value;return e;}
void Book::hear(const groupevents::Event& e){
    if(e.kind!="setting"||e.own||e.party<=0||e.key<1||e.key>world::orderflags::SettingIdMost||e.value<0||e.value>world::orderflags::SettingValueMost)return;
    others_[e.key][e.party]={e.name.empty()?"player "+std::to_string(e.party):e.name,e.value};
}
std::vector<std::string> Book::differences(int64_t id) const{
    std::vector<std::string> out;auto m=mine_.find(id);auto o=others_.find(id);
    if(m==mine_.end()||o==others_.end())return out;
    for(auto& p:o->second)
#ifndef MUTANT_SETTINGSMATCH_SAME
        if(p.second.second!=m->second)
#endif
            out.push_back(p.second.first+"="+std::to_string(p.second.second));
    return out;
}
std::string Book::warn(int64_t id){
    auto d=differences(id);std::string text;
    if(!d.empty()){text="setting "+std::to_string(id)+" differs in the group (here "+std::to_string(mine_[id])+"):";for(auto& s:d)text+=" "+s;}
    auto& l=last_[id];if(text==l)return {};
    l=text;return text;
}
}
