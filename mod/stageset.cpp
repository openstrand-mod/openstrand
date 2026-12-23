#include "stageset.h"
#include <algorithm>
#include <cmath>
#include <set>
namespace mod::stageset {
void Set::made(const Want& w,uint32_t record,uint64_t now){++tries_[w.id];if(record)mine_[w.id]={w,record,now,false};}
void Set::removed(uint32_t r){old_.erase(std::remove(old_.begin(),old_.end(),r),old_.end());}
std::vector<uint32_t> Set::records() const {auto v=old_;for(auto& m:mine_)v.push_back(m.second.record);return v;}
Step Set::step(const std::vector<Want>& wants,const std::vector<Seen>& seen,const std::array<double,3>& focus,uint64_t now){
    Step s;std::map<uint32_t,uint8_t> there;for(auto& x:seen)there[x.record]=x.state;
    std::map<std::string,const Want*> want;for(auto& w:wants)want[w.id]=&w;
    for(auto it=mine_.begin();it!=mine_.end();){auto& m=it->second;const auto w=want.find(it->first);const bool stands=there.count(m.record)!=0;
        if(stands)m.stood=true;
        if(w==want.end()||!w->second->same(m.want)){if(stands||!m.stood)old_.push_back(m.record);tries_.erase(it->first);it=mine_.erase(it);continue;}
        if(!stands&&(m.stood||now>=m.at+AppearMs)){if(!m.stood)old_.push_back(m.record);it=mine_.erase(it);continue;}   // gone, or it never came: asked for again below; one that comes after all is taken down (live bld1: two ramps, one of them nobody's)
        ++it;}
    for(size_t i=0;i<old_.size();){const auto x=there.find(old_[i]);
        if(x!=there.end()&&x->second!=3)s.remove.push_back(old_[i]);
        ++i;}
    for(auto& w:wants){if(s.build.size()>=BuildsPerStep)break;
        if(mine_.count(w.id)||tries_[w.id]>=Tries||std::hypot(w.at[0]-focus[0],w.at[1]-focus[1])>NearMetres)continue;
        s.build.push_back(w);}
    return s;
}
}
