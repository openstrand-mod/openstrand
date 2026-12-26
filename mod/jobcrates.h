#pragma once
// The crates of a job that everybody in its run shares (docs/design/case-ledger.md, "A job's crates"): which of them this game is to make, and what the run is told
// of each (jobs::Sample::Piece): where it is, who has it, whether he had it last. By the case ledger, which knows them by their number; with nobody to share them
// with, or no ledger, by what this game has made itself (cargoset.h). Pure: no game and no network.
#include "cargoset.h"
#include "caseledger.h"
#include "jobs.h"
#include <cmath>
#include <functional>
#include <optional>
namespace mod::jobcrates {
using Vec3=std::array<double,3>;                                      // game axes, z up
using Ledger=std::map<uint32_t,caseledger::Core::CrateNow>;           // Core::crates()
enum class Books : uint8_t { Own, Asked, Known };                     // Own: every game has crates of its own; Asked: the server has not said yet which of them have been made; Known
struct Place { Vec3 at{};bool with=false;double life=1; };                          // of a record: where it is; with: on his back, or on a vehicle or cart of his that is beside him; life: how much of what is in it is unharmed, 0 to 1
struct Other { uint64_t id=0;Vec3 at{}; };                            // somebody else in the run, seen now
using PlaceOf=std::function<std::optional<Place>(uint32_t index,uint64_t slot)>;   // of the record with this handle, or (0) at this index
using LifeOf=std::function<double(uint32_t hash,float contents)>;        // how much of it that is, of a crate of this kind (1: not known)
constexpr uint64_t AfterMs=3000,FirstMs=15000;constexpr double BesideMetres=10;
class Crates {
public:
    // Which of them this game does not make now (Want::wait). What the ledger has is made or gone for good. What it has not: whoever began the run makes it as soon as
    // he is near its place, anybody else a little later, and later still while somebody who comes first is there: the one who began it, or whoever is nearer. (All of
    // them would make it at once, and all but one of those would be taken away again.) While it is counted down (counting) only whoever began it makes any: who is in it
    // with him is heard of once it runs, so nobody could be seen to come first.
    void turns(Books books,bool began,std::vector<cargoset::Want>& wants,const Ledger& ledger,const Vec3& me,const std::vector<Other>& others,uint64_t starter,uint64_t now,bool counting=false){
        for(auto& w:wants){
            const double far=ground(w.at,me);if(far>cargoset::NearMetres)near_.erase(w.number);
            const uint64_t since=far<=cargoset::NearMetres?near_.emplace(w.number,now).first->second:now;
            w.wait=false;if(books==Books::Own)continue;
#ifndef MUTANT_JOBCRATES_UNASKED
            if(books==Books::Asked){w.wait=!began;continue;}
#endif
#ifndef MUTANT_JOBCRATES_MADE_AGAIN
            if(ledger.count(w.number)){w.wait=true;continue;}
#endif
#ifndef MUTANT_JOBCRATES_WHILE_COUNTING
            if(counting&&!began){w.wait=true;near_[w.number]=now;continue;}
#else
            (void)counting;
#endif
            bool first=false;for(auto& o:others){const double d=ground(w.at,o.at);first|=d<far||(o.id==starter&&d<=cargoset::NearMetres);}
#ifndef MUTANT_JOBCRATES_ALL_AT_ONCE
            w.wait=!began&&now<since+(first?FirstMs:AfterMs);
#else
            (void)since;(void)first;
#endif
        }}
    // What the run is told. own: what this game made or is to make (cargoset::Step::pieces).
    std::vector<jobs::Sample::Piece> pieces(Books books,const std::vector<cargoset::Want>& wants,const std::vector<cargoset::Piece>& own,const Ledger& ledger,const PlaceOf& place,const LifeOf& life={}){
        using Now=caseledger::Core::CrateNow;std::vector<jobs::Sample::Piece> v;
        for(auto& w:wants){
            jobs::Sample::Piece x;x.number=w.number;x.at=point(w.at);x.there=false;
            if(const auto l=ledger.find(w.number);books==Books::Known&&l!=ledger.end()){const Now& c=l->second;
                if(c.is==Now::Gone){had_.erase(w.number);continue;}
                x.at={c.at[0],c.at[1],c.at[2]};                                       // the ledger's axes are the job's
                if(life)x.life=life(w.hash,c.contents);
#ifndef MUTANT_JOBCRATES_HAD_FOR_GOOD
                if(c.is==Now::Others||c.is==Now::Mule)had_.erase(w.number);
#endif
                if(c.is==Now::Mule){v.push_back(x);continue;}                         // it is nowhere it could count, and he is led to who has it
                x.there=true;x.others=c.is==Now::Others;
                if(!x.others){if(c.is==Now::Mine)had_.insert(w.number);
                    if(const auto p=c.slot?place(0,c.slot):std::nullopt){x.at=point(p->at);x.carried=p->with;x.life=p->life;if(p->with)had_.insert(w.number);}
                    x.his=had_.count(w.number)>0;}
                v.push_back(x);continue;}
            const cargoset::Piece* o=nullptr;for(auto& k:own)if(k.number==w.number)o=&k;
            if(!o){had_.erase(w.number);continue;}                                    // made here, and gone
            if(o->there){x.there=true;const auto p=place(o->index,0);x.at=point(p?p->at:o->at);x.carried=p?p->with:o->carried;if(p)x.life=p->life;
                if(x.carried)had_.insert(w.number);x.his=books==Books::Own||had_.count(w.number);}
            v.push_back(x);}
        return v;}
    void clear(){near_.clear();had_.clear();}
private:
    static double ground(const Vec3& a,const Vec3& b){return std::hypot(a[0]-b[0],a[1]-b[1]);}
    static jobs::Point point(const Vec3& p){return {p[0],p[2],p[1]};}
    std::map<unsigned,uint64_t> near_;std::set<unsigned> had_;                       // near its place since; whose last holder was he
};
}
