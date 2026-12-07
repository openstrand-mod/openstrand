#include "colours.h"
#include "fast_timers.h"
#include "../world/json.h"
#include <chrono>
namespace mod::colours {
std::optional<Roster> parse(const std::string& body){
    try{
        if(body.size()>128*1024)return std::nullopt;
        auto d=json::parseFile(body,128*1024);
        if(d.get("format").integer()!=1||d.get("palette").integer()!=1||!d.get("players").isArray()||d.get("players").items().size()>1024)return std::nullopt;
        Roster roster;
        for(const auto& p:d.get("players").items()){
            const auto s=p.get("id").string();uint64_t id=0;
            if(s.empty()||s.size()>20||(s.size()>1&&s[0]=='0'))return std::nullopt;
            for(char c:s){if(c<'0'||c>'9'||id>(UINT64_MAX-uint64_t(c-'0'))/10)return std::nullopt;id=id*10+uint64_t(c-'0');}
#ifndef MUTANT_COLOURS_PARSE
            if(!id||!p.get("colour").isInt()||!world::colours::valid(p.get("colour").integer())||roster.count(id))return std::nullopt;
#endif
            roster[id]=unsigned(p.get("colour").integer());
        }
        return roster;
    }catch(const std::exception&){return std::nullopt;}
}
Link::Link(Get get):fetch_(std::move(get)),thread_([this]{run();}){}
Link::~Link(){{std::lock_guard<std::mutex> g(lock_);stop_=true;}wake_.notify_all();thread_.join();}
std::string describe(const Roster& roster){
    std::string out="COLOURS "+std::to_string(roster.size())+(roster.size()==1?" player:":" players:");
    for(const auto& [id,index]:roster){
#ifndef MUTANT_COLOURS_DESCRIBE
        out+=" "+std::to_string(id)+"="+(world::colours::valid(index)?world::colours::Palette[index].name:"?");
#else
        out+=" "+std::to_string(id);(void)index;
#endif
    }
    return out+"\n";
}
Roster Link::roster() const {std::lock_guard<std::mutex> g(lock_);return roster_;}
uint32_t lookup(const Roster& roster,uint64_t id){
#ifndef MUTANT_COLOURS_LOOKUP
    auto it=roster.find(id);return it==roster.end()?0:rgb(int(it->second));
#else
    (void)id;return roster.empty()?0:rgb(int(roster.begin()->second));
#endif
}
uint32_t Link::get(uint64_t id) const {std::lock_guard<std::mutex> g(lock_);return lookup(roster_,id);}
void Link::run(){
    std::unique_lock<std::mutex> g(lock_);
    while(!stop_){g.unlock();Result r;try{r=fetch_();}catch(const std::exception&){}auto next=r.status==200?parse(r.body):std::nullopt;g.lock();
        if(next)roster_=std::move(*next);else if(r.status==401||r.status==403)roster_.clear();
        const auto& t=mod::activeTimers();
        wake_.wait_for(g,std::chrono::milliseconds(next?t.coloursPollMs:t.coloursBackoffMs),[this]{return stop_;});
    }
}
}
