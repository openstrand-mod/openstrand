#include "raid.h"
#include <algorithm>
#include <cmath>
namespace mod::raid {
namespace {
bool near(const Vec3& a,const Vec3& b){return std::hypot(a[0]-b[0],a[2]-b[2])<=TakeMetres&&std::fabs(a[1]-b[1])<=TakeHigh;}
void home(Crate& c,uint64_t ms){c.is=Is::Home;c.by=0;c.at=c.home;c.since=ms;}
void lies(Crate& c,const Vec3& at,uint64_t ms){c.is=Is::Lies;c.by=0;c.at=at;c.since=ms;c.far=0;}
}
void Raid::begin(const std::vector<std::pair<unsigned,Vec3>>& homes){
    crates_={};saidAt_=0;on_=false;
    for(auto& h:homes)if(h.first<SidesMost){auto& c=crates_[h.first];if(c.there)continue;c.there=true;c.home=c.at=h.second;on_=true;}}
std::optional<unsigned> Raid::carries(uint64_t player) const {
    for(unsigned i=0;i<SidesMost;++i)if(crates_[i].there&&crates_[i].is==Is::Carried&&crates_[i].by==player)return i;
    return std::nullopt;}
std::vector<Said> Raid::step(const Self& me,uint64_t ms){
    std::vector<Said> v;if(!on_)return v;
    for(auto& c:crates_)if(c.there){
#ifndef MUTANT_RAID_WAITS_FOR_THE_DEAD
        if(c.is==Is::Carried&&c.by!=me.id&&ms>=c.told+QuietMs)lies(c,c.at,ms);
#endif
        if(c.is==Is::Lies&&ms>=c.since+LiesMs)home(c,ms);}
    if(const auto mine=carries(me.id)){
        auto& c=crates_[*mine];
#ifndef MUTANT_RAID_NEVER_DROPS
        if(!me.able){lies(c,c.at,ms);v.push_back({*mine,Did::Dropped});return v;}                       // where he was a moment ago: by now he may have been set down in his base
#endif
        c.at=me.at;
        if(me.home){home(c,ms);v.push_back({*mine,Did::Brought});}
        else if(ms>=saidAt_+SayAgainMs){saidAt_=ms;v.push_back({*mine,Did::Took,true});}
        return v;}
    if(!me.able||me.busy)return v;
    for(unsigned i=0;i<SidesMost;++i){auto& c=crates_[i];if(!c.there||c.is==Is::Carried||!near(me.at,c.at))continue;
        if(i==me.side){if(c.is==Is::Lies){home(c,ms);v.push_back({i,Did::SentHome});}continue;}
#ifndef MUTANT_RAID_TWO_AT_ONCE
        if(carries(me.id))continue;
#endif
        c.is=Is::Carried;c.by=me.id;c.at=me.at;c.since=saidAt_=ms;v.push_back({i,Did::Took});}
    return v;}
bool Raid::heard(uint64_t player,unsigned hisSide,const Said& s,const Vec3& where,uint64_t ms){
    if(!on_||s.side>=SidesMost||!crates_[s.side].there||!player)return false;
    auto& c=crates_[s.side];
    switch(s.did){
        case Did::Took:
            if(hisSide==s.side)return false;
            if(c.is==Is::Carried){
                if(c.by==player){follow(player,where,ms);c.told=ms;return false;}
                // Two at the same time: everyone gives it to the same one. Later than that: that the other lost it was not heard here.
#ifndef MUTANT_RAID_BOTH_HAVE_IT
                if(ms<c.since+SameMs&&c.by<player)return false;
#endif
            }
            c.is=Is::Carried;c.by=player;c.at=where;c.since=c.told=ms;return true;
        case Did::Dropped:if(c.is!=Is::Carried||c.by!=player)return false;follow(player,where,ms);lies(c,c.at,ms);return true;
        case Did::SentHome:if(hisSide!=s.side||c.is!=Is::Lies)return false;home(c,ms);return true;
        case Did::Brought:if(hisSide==s.side)return false;home(c,ms);return true;}
    return false;}
void Raid::follow(uint64_t player,const Vec3& where,uint64_t ms){
    const auto s=carries(player);if(!s)return;auto& c=crates_[*s];
#ifndef MUTANT_RAID_DROPS_IN_THE_BASE
    if(std::hypot(where[0]-c.at[0],where[1]-c.at[1],where[2]-c.at[2])>JumpMetres){if(!c.far)c.far=ms;if(ms<c.far+JumpMs)return;}
#endif
    c.far=0;c.at=where;}
void Raid::gone(uint64_t player,const Vec3& where,uint64_t ms){if(const auto s=carries(player))lies(crates_[*s],where,ms);}
}
