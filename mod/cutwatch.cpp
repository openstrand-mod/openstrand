#include "cutwatch.h"
#include "../world/json.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
namespace mod::cutwatch {
namespace sc=st::storycat;
const char* modeName(Mode m){return m==Mode::Off?"off":m==Mode::Anywhere?"anywhere":"near";}
bool parseMode(const std::string& s,Mode& out){
    if(s=="off"){out=Mode::Off;return true;}
    if(s=="near"){out=Mode::Near;return true;}
    if(s=="anywhere"){out=Mode::Anywhere;return true;}
    return false;
}

// ---- the server's rule
void Policy::read(const std::string& body,uint64_t now){
#ifdef MUTANT_CUTWATCH_POLICY_STICKY
    if(read_)return;
#endif
    std::string rule="players";
    try{
        auto d=json::parse(body);
        if(!d.get("format").isInt()||d.get("format").integer()!=1||!d.get("settings").isArray())throw std::runtime_error("not a policy");
        bool seen=false;
        for(auto& s:d.get("settings").items()){
            if(s.get("key").string()!="cutscene_watch")continue;
            if(seen)throw std::runtime_error("duplicate cutscene_watch rule");
            seen=true;const auto value=s.get("value").string();Mode m;
            if(value=="players"||parseMode(value,m))rule=value;   // a value this mod does not know means players
        }
    }catch(const std::exception&){
#ifdef MUTANT_CUTWATCH_POLICY_FLAP
        rule_="players";at_=now;read_=true;
#endif
        return;   // a lost or malformed answer keeps the last good one
    }
    rule_=rule;at_=now;read_=true;
}
std::string Policy::rule(uint64_t now) const{
    bool fresh=read_&&now>=at_&&now-at_<=PolicyAgeMs;
#ifdef MUTANT_CUTWATCH_POLICY_AGE
    fresh=read_;
#endif
    return fresh?rule_:"players";
}
Mode effective(const std::string& rule,const std::string& own){
    Mode m=Mode::Near;
#ifndef MUTANT_CUTWATCH_POLICY_OWN
    if(rule!="players"&&parseMode(rule,m))return m;
#endif
    if(parseMode(own,m))return m;
    return Mode::Near;
}

// ---- lengths and passages
double rowSeconds(int row){
    if(row<0)return -1;
    int best=0;
    for(int i=0;i<sc::kRootCount;++i){
        if(sc::kRoots[i].row!=row)continue;
#ifndef MUTANT_CUTWATCH_LENGTH_SHORTEST
        if(sc::kRoots[i].stop>best)best=sc::kRoots[i].stop;
#else
        if(best==0||(sc::kRoots[i].stop>0&&sc::kRoots[i].stop<best))best=sc::kRoots[i].stop;
#endif
    }
    const double s=best/StopFramesPerS;
    return s>=LengthMinS?s:-1;
}
double rootSeconds(const uint8_t* guid){
    const sc::RootRow* r=sc::Root(sc::FindRoot(guid));
    if(!r)return -1;
    if(r->row>=0){const double s=rowSeconds(r->row);if(s>=0)return s;}
    const double s=r->stop/StopFramesPerS;
    return s>=LengthMinS?s:-1;
}
bool tooShort(double len,int shortS){
#ifndef MUTANT_CUTWATCH_SHORT_UNKNOWN
    if(len<0)return false;                                  // not known: long
#endif
    return shortS>0&&len<double(shortS);
}
bool roomPassage(const uint8_t* guid){
    const sc::RootRow* r=sc::Root(sc::FindRoot(guid));
    if(!r)return false;
    if(sc::RootClassOf(*r)==sc::kRootRoom)return true;
#ifndef MUTANT_CUTWATCH_PASSAGE_LIFT
    return r->name&&std::strncmp(r->name,"sqCs50S0091",11)==0&&r->name[11]>='0'&&r->name[11]<='4'&&r->name[12]==0;
#else
    return false;
#endif
}

// ---- the move guard
const char* guardWhy(const GuardIn& in){
    if(in.room)return "this game is in its private room";
#ifndef MUTANT_CUTWATCH_GUARD_LEADER
    if(in.leader)return "the leader was in a private room, or in its passage, when they started the cutscene";
#endif
    if(in.passage)return "a private room's lift or room cutscene plays here";
#ifndef MUTANT_CUTWATCH_GUARD_AFTER
    auto recent=[](double ago){return ago>=0&&ago<AfterRoomMs;};
    if(recent(in.leftAgoMs))return "this game left its private room under 10 s ago";
    if(recent(in.passageAgoMs))return "a private room's lift or room cutscene ended under 10 s ago";
#endif
    return nullptr;
}
void Tracker::feed(double now,bool room,bool passage){
    if(room_&&!room)leftAt_=now;
    if(passage_&&!passage)passageEndAt_=now;
    room_=room;passage_=passage;
}
GuardIn Tracker::in(double now) const{
    GuardIn g;g.room=room_;g.passage=passage_;
    g.leftAgoMs=leftAt_>=0?now-leftAt_:-1;g.passageAgoMs=passageEndAt_>=0?now-passageEndAt_:-1;
    return g;
}

// ---- the line
namespace {
const char* compass(double east,double north){
    static const char* const names[8]={"north","north-east","east","south-east","south","south-west","west","north-west"};
    double a=std::atan2(east,north);   // 0 north, clockwise (+x east, +y north)
    int i=int(std::lround(a/(3.14159265358979323846/4)));i=((i%8)+8)%8;
    return names[i];
}
std::string cleaned(const std::string& name){
    std::string out;
    for(unsigned char c:name){if(c<0x20||c==0x7f)continue;if(out.size()>=16)break;out.push_back(char(c));}
    return out;
}
}
std::string friendName(const std::string& name){const auto who=cleaned(name);return who.empty()?"A friend":who;}
std::string toldText(const std::string& name,bool otherArea,double metres,double east,double north){
    const auto who=cleaned(name);
    std::string where;
    if(otherArea)where=" in another area";
    else if(metres>=0){
        char b[32];
        if(metres<1000)std::snprintf(b,sizeof b,"%ld m",std::lround(metres));else std::snprintf(b,sizeof b,"%.1f km",metres/1000.0);
        where=std::string(" ")+b;
        if(std::sqrt(east*east+north*north)>=5)where+=std::string(" ")+compass(east,north);
    }
    return (who.empty()?"A friend":who)+" started a cutscene"+where+". You keep playing.";
}

// ---- the wire
int encodeArea(int area,bool guarded){
#ifndef MUTANT_CUTWATCH_AREA_WIRE
    return guarded&&area>=0&&area<GuardAreaOffset?area+GuardAreaOffset:area;
#else
    (void)guarded;return area;
#endif
}
int decodeArea(int wire,bool& guarded){
    guarded=wire>=GuardAreaOffset;
    return guarded?wire-GuardAreaOffset:wire;
}
}
