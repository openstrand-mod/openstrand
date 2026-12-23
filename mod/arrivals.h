#pragma once
// Somebody has come to the server while he plays: said once, so that two who are there at the same time know of each other. Who is there already when he
// arrives is not news (the finder's first hint says it), nor is somebody who was gone for a moment, nor anybody where many are: there it would never end. Pure: the caller hands over the server's list.
#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>
namespace mod::arrivals {
constexpr size_t Busy=8;   // so many others here: nothing is said any more
constexpr uint64_t GoneMs=10*60*1000,EveryMs=20000;   // away for so long: news again; at most one line in this time
struct One { uint64_t id=0;std::string name; };
class Watch {
public:
    // key: what shows who is here. "" when there is nothing to say.
    std::string saw(const std::vector<One>& here,const std::set<uint64_t>& quiet,const std::string& key,uint64_t now){
        for(auto& o:here){
            const auto i=seen_.find(o.id);const bool news=begun_&&o.id&&(i==seen_.end()||now-i->second>=GoneMs);seen_[o.id]=now;
#ifndef MUTANT_ARRIVALS_SILENCED
            if(news&&!quiet.count(o.id))come_.push_back(o);
#else
            (void)quiet;if(news)come_.push_back(o);
#endif
        }
        begun_=true;
#ifndef MUTANT_ARRIVALS_CROWD
        if(here.size()>=Busy){come_.clear();return {};}
#endif
        come_.erase(std::remove_if(come_.begin(),come_.end(),[&](const One& c){return std::none_of(here.begin(),here.end(),[&](const One& o){return o.id==c.id;});}),come_.end());   // gone again before it was said
        if(come_.empty()||(saidAt_&&now<saidAt_+EveryMs))return {};
        const std::string s=come_.size()==1?(come_[0].name.empty()?std::string("A porter"):come_[0].name)+" has come to this server. ":std::to_string(come_.size())+" players have come to this server. ";
        come_.clear();saidAt_=now;return s+key+" shows who is here.";}
private:
    std::map<uint64_t,uint64_t> seen_;std::vector<One> come_;bool begun_=false;uint64_t saidAt_=0;
};
}
