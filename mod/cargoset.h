#pragma once
// A job's own cargo in this game: each piece made once at its place when someone is near, known by the record the game made for
// it, followed while it is carried or lies somewhere, and taken away when the run is over. A piece whose record is gone (broken,
// recycled) is lost: it is not made again, and its number is never looked at again. Arms and gear may come back: a while after one was taken
// or is gone another lies at its place, and what he took stays his until the run is over. Pure: the calls are the caller's.
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>
namespace mod::cargoset {
struct Want { std::string id;uint32_t hash=0;std::array<double,3> at{};unsigned back=0;bool gone=false;unsigned number=0;bool wait=false; };   // game axes; back: seconds until there is another one, 0 never; gone: only for one that is gone, not for one he took; number: which of the job's crates, known by it to everybody in the run (0: his alone); wait: not to be made now
struct Seen { uint32_t index=0,hash=0;bool lying=false,carried=false;std::array<double,3> at{};uint64_t handle=0; };      // a cargo record; carried: by this porter; handle: this very one's, 0 not known
struct Piece { std::string id;std::array<double,3> at{};bool there=false,carried=false;uint32_t index=0;unsigned number=0; };   // there: made, with this record; else where it will be
constexpr double NearMetres=300,MatchMetres=6;constexpr uint64_t AppearMs=8000;constexpr unsigned MakesPerStep=2;
constexpr unsigned AgainMost=20;   // so many times one comes back in a run
constexpr double FallenMetres=30;   // never carried and this far under its place: it fell through the ground, and is made again
// Where the crate number `i` of those he begins with lies: around him, the first one before him, in rings that leave him room to stand.
inline std::array<double,3> around(const std::array<double,3>& at,double yaw,unsigned i){
    unsigned ring=0;while(i>=6*(ring+1)){i-=6*(ring+1);++ring;}
    const double r=1.4+.9*ring,a=yaw+6.28318530718*i/(6*(ring+1));return {at[0]+std::sin(a)*r,at[1]+std::cos(a)*r,at[2]};}
struct Step { std::vector<Want> make;std::vector<uint32_t> remove;std::vector<Piece> pieces,found,lift;std::vector<std::string> lost; };   // found: made since the last step, where it lies; lift: it fell through the ground, to be put back at its place
class Set {
public:
    // running: the run is under way (its cargo is made); false: whatever is left of it goes. Never with a table that could not be read.
    Step step(const std::vector<Want>&,bool running,const std::vector<Seen>&,const std::array<double,3>& porter,uint64_t now);
    bool idle() const {return mine_.empty();}
    void forget(){mine_.clear();again_.clear();}
    // A record that is the run's own: one it has, or one of a kind it waits for, at its place. nullptr: it is none.
    const Want* of(uint32_t index,uint32_t hash,const std::array<double,3>& at) const {
        for(auto& [id,m]:mine_){if(m.lost)continue;if(m.index>=0?uint32_t(m.index)==index:m.want.hash==hash&&!m.before.count(index)&&std::hypot(at[0]-m.want.at[0],at[1]-m.want.at[1])<=MatchMetres)return &m.want;}
        return nullptr;}
    bool has(uint32_t index,uint32_t hash,const std::array<double,3>& at) const {return of(index,hash,at)!=nullptr;}
    // The records it has, those he took of what comes back among them: none of them is his for good.
    std::vector<uint32_t> records() const {std::vector<uint32_t> v;for(auto& [id,m]:mine_)if(!m.lost&&m.index>=0)v.push_back(uint32_t(m.index));return v;}
    // The game has loaded a save, which holds nothing of a run (jobsaves.h): what is gone since is not lost, it is made again at its place. Which those are.
    std::vector<std::string> loaded(const std::vector<Seen>& seen){std::map<uint32_t,const Seen*> by;for(auto& x:seen)by[x.index]=&x;std::vector<std::string> gone;
        for(auto it=mine_.begin();it!=mine_.end();){auto& m=it->second;const auto x=m.index>=0?by.find(uint32_t(m.index)):by.end();
            bool same=x!=by.end()&&x->second->hash==m.want.hash;
#ifndef MUTANT_CARGOSET_HIS_OWN_KIND
            same=same&&(!m.handle||!x->second->handle||m.handle==x->second->handle);   // his own of the same kind, at that number in the save
#endif
            if(m.lost||same){++it;continue;}
            gone.push_back(it->first);it=mine_.erase(it);}
        return gone;}
    std::set<unsigned> coming() const {std::set<unsigned> n;for(auto& [id,m]:mine_)if(!m.lost&&m.index<0&&m.want.number)n.insert(m.want.number);return n;}   // asked for, and no record yet
private:
    struct Mine { Want want;uint64_t at=0,handle=0;int64_t index=-1;bool lost=false,moved=false,taken=false;uint64_t goneAt=0;std::set<uint32_t> before; };   // before: records of its kind that were there already; taken: another one has its place
    std::map<std::string,Mine> mine_;std::map<std::string,unsigned> again_;
};
inline Step Set::step(const std::vector<Want>& wants,bool running,const std::vector<Seen>& seen,const std::array<double,3>& p,uint64_t now){
    Step s;std::map<uint32_t,const Seen*> by;for(auto& x:seen)by[x.index]=&x;
    std::set<uint32_t> taken;for(auto& m:mine_)if(m.second.index>=0)taken.insert(uint32_t(m.second.index));
    for(auto& [id,m]:mine_){if(m.lost)continue;
        if(m.index<0){const Seen* best=nullptr;double d=MatchMetres;
            for(auto& x:seen){const double away=std::hypot(x.at[0]-m.want.at[0],x.at[1]-m.want.at[1]);
                if(x.hash==m.want.hash&&x.lying&&!m.before.count(x.index)&&!taken.count(x.index)&&away<=d){best=&x;d=away;}}
            if(best){s.found.push_back({id,best->at,true,false,best->index});m.index=best->index;m.handle=best->handle;taken.insert(best->index);}
            else if(now>=m.at+AppearMs){m.lost=true;s.lost.push_back(id);}}
        else if(const auto x=by.find(uint32_t(m.index));x==by.end()||x->second->hash!=m.want.hash){m.lost=true;m.index=-1;s.lost.push_back(id);}
        else if(x->second->carried)m.moved=true;}
    // One that comes back: what he has keeps its record under a name of its own, and the place is free.
    if(running){std::map<std::string,Mine> kept;
        for(auto it=mine_.begin();it!=mine_.end();){auto& m=it->second;
            if(!m.want.back||m.taken||(!m.lost&&(m.want.gone||!m.moved))){++it;continue;}
            if(!m.goneAt)m.goneAt=now;
            auto& n=again_[it->first];if(now<m.goneAt+uint64_t(m.want.back)*1000||n>=AgainMost){++it;continue;}
            ++n;if(!m.lost){m.taken=true;kept[it->first+"+"+std::to_string(n)]=m;}
            it=mine_.erase(it);}
        for(auto& k:kept)mine_[k.first]=std::move(k.second);}
    // No longer wanted, or wanted somewhere else (a draft being built): it goes, and comes again where it is wanted now.
    if(running)for(auto it=mine_.begin();it!=mine_.end();){auto& m=it->second;const Want* w=nullptr;
        if(m.taken){if(m.lost)it=mine_.erase(it);else ++it;continue;}
        for(auto& x:wants)if(x.id==it->first)w=&x;
        if((w&&w->hash==m.want.hash&&w->at==m.want.at)||(!m.lost&&m.index<0)){++it;continue;}
        if(!m.lost)s.remove.push_back(uint32_t(m.index));
        it=mine_.erase(it);}
    if(running)for(auto it=mine_.begin();it!=mine_.end();){auto& m=it->second;const auto x=m.index>=0?by.find(uint32_t(m.index)):by.end();
        if(m.lost||m.moved||x==by.end()||x->second->at[2]>=m.want.at[2]-FallenMetres){++it;continue;}
#ifndef MUTANT_CARGOSET_FALLEN_ANEW
        if(m.want.number){s.lift.push_back({it->first,m.want.at,true,false,uint32_t(m.index),m.want.number});++it;continue;}   // the others know this very one: another would be a second
#endif
        s.remove.push_back(uint32_t(m.index));it=mine_.erase(it);}
    if(!running){
        for(auto it=mine_.begin();it!=mine_.end();){auto& m=it->second;
            if(!m.lost&&m.index<0){++it;continue;}   // still on its way: it goes once it is here
            if(!m.lost)s.remove.push_back(uint32_t(m.index));
            it=mine_.erase(it);}
        again_.clear();return s;}
    for(auto& w:wants){
        auto it=mine_.find(w.id);
        if(it==mine_.end()){
            if(!w.wait&&s.make.size()<MakesPerStep&&std::hypot(w.at[0]-p[0],w.at[1]-p[1])<=NearMetres){
                Mine m;m.want=w;m.at=now;for(auto& x:seen)if(x.hash==w.hash)m.before.insert(x.index);
                mine_[w.id]=std::move(m);s.make.push_back(w);}
            s.pieces.push_back({w.id,w.at,false,false,0,w.number});continue;}
        const auto& m=it->second;if(m.lost)continue;
        if(m.index<0){s.pieces.push_back({w.id,w.at,false,false,0,w.number});continue;}
        const auto& x=*by[uint32_t(m.index)];s.pieces.push_back({w.id,x.carried?p:x.at,true,x.carried,uint32_t(m.index),w.number});}
    return s;
}
}
