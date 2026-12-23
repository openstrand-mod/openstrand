#pragma once
// The first flights of a player who has not built before: five things to try, ticked off in any order as he does them, on a small card.
// When all are done, or after a few flights, it never comes again. Pure: the caller says what it sees, draws the rows and keeps the text of `kept`.
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>
namespace mod::firststeps {
enum Step : unsigned { Take, Put, Fly, Change, Play, Steps };
constexpr unsigned All=(1u<<Steps)-1,FlightsMost=4;constexpr double FarEnough=25;constexpr uint64_t DoneMs=9000;
struct Seen { bool catalogue=false;size_t things=0;uint64_t revision=0;std::string hand;std::array<double,3> eye{}; };
struct Row { std::string key,text;bool done=false; };
class Guide {
public:
    // kept: what `kept` gave the last time ("" nothing yet); built: he has jobs of his own already, so there is nothing to show him.
    explicit Guide(const std::string& kept={},bool built=false){
        char* end=nullptr;did_=unsigned(std::strtoul(kept.c_str(),&end,10))&All;if(end&&*end)flights_=unsigned(std::strtoul(end,nullptr,10));
#ifndef MUTANT_FIRSTSTEPS_ALWAYS
        if(built&&kept.empty())did_=All;
#else
        (void)built;
#endif
        over_=did_==All||flights_>=FlightsMost;}
    std::string kept() const {return std::to_string(did_)+" "+std::to_string(flights_)+"\n";}
    // A flight begins: what is there now counts for nothing.
    void begin(const Seen& s){flying_=true;last_=s;far_=0;if(!over_)++flights_;changed_=true;}
    void end(){flying_=false;if(did_==All||flights_>=FlightsMost)over_=true;}
    void saw(const Seen& s,uint64_t now){
        if(!flying_||over_||did_==All)return;
        if(last_.catalogue&&!s.catalogue&&s.hand!=last_.hand)tick(Take,now);
        if(!s.catalogue&&!last_.catalogue&&s.hand!=last_.hand)last_.hand=s.hand;      // from the bar: not the catalogue
        if(s.things>last_.things)tick(Put,now);
        else if(s.revision!=last_.revision&&s.things==last_.things&&s.things>1)tick(Change,now);
        double d=0;for(size_t i=0;i<3;++i)d+=(s.eye[i]-last_.eye[i])*(s.eye[i]-last_.eye[i]);
        d=std::sqrt(d);if(d<40)far_+=d;if(far_>=FarEnough)tick(Fly,now);             // a jump of the view is not his flying
        const auto hand=s.catalogue?last_.hand:s.hand;last_=s;last_.hand=hand;}
    void plays(uint64_t now){if(flying_&&!over_)tick(Play,now);}
    void takes(uint64_t now){if(flying_&&!over_)tick(Take,now);}                      // a whole job, which does not stay in the hand
    bool did(Step s) const {return did_>>s&1;}
    bool over() const {return over_;}
    bool changed(){return std::exchange(changed_,false);}                             // to be kept now
    // The card: nothing when it is over; for a moment after the last of them, that it is done.
    bool shown(uint64_t now) const {return flying_&&!over_&&(did_!=All||now<doneAt_+DoneMs);}
    std::string title() const {return did_==All?"That is all you need":"First steps";}
    // rise: the two keys that go up and down.
    std::vector<Row> rows(bool pad,const std::string& rise="E Q") const {
        if(did_==All)return {{pad?"Back":"H",pad?"the catalogue has everything there is":"shows every key",false}};
        return {{pad?"Back":"Tab","Take something from the catalogue",did(Take)},{pad?"A":"Click","Put it on the ground",did(Put)},{pad?"L stick":"W A S D","Fly around, up and down with "+(pad?std::string("LT RT"):rise),did(Fly)},
                {pad?"D-pad":"Arrows","Choose it and change a setting",did(Change)},{pad?"Start":"Enter","Play it",did(Play)}};}
private:
    void tick(Step s,uint64_t now){if(did(s))return;did_|=1u<<s;changed_=true;if(did_==All)doneAt_=now;}
    unsigned did_=0,flights_=0;bool over_=false,flying_=false,changed_=false;Seen last_;double far_=0;uint64_t doneAt_=0;
};
}
