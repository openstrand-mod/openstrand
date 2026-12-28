#include "suitcolor.h"
#include <sstream>
namespace mod::suitcolor {
namespace {bool colour(int c){return c>=0&&c<Colours;}}
std::string encode(const Memory& m){return "suit v1 "+std::to_string(m.was)+" "+std::to_string(m.put)+" "+std::to_string(m.yielded)+"\n";}
Memory decode(const std::string& text){
    std::istringstream in(text);std::string a,b;Memory m;
    if(!(in>>a>>b>>m.was>>m.put>>m.yielded)||a!="suit"||b!="v1")return {};
    for(int c:{m.was,m.put,m.yielded})if(c!=AsInGame&&!colour(c))return {};
    return m;}
std::optional<uint8_t> Keeper::step(uint64_t now,uint64_t world,bool busy,bool room,int want,int now_){
#ifndef MUTANT_SUIT_ROOM_UNSEEN
    if(room)roomSeen_=true;
#endif
    if(!world){world_=0;settled_=false;return {};}
    if(world!=world_){world_=world;settled_=false;rounds_=0;since_=now;}
#ifndef MUTANT_SUIT_BUSY
    if(busy){since_=now;return {};}
#endif
    if(now<since_+SettleMs||now<next_||!colour(now_))return {};
    next_=now+CheckMs;
    if(want!=want_){want_=want;rounds_=0;if(settled_)roomSeen_=false;}
    // The player picked another one in the private room: in this world, or in the one the room gives back.
    if(m_.put!=AsInGame&&now_!=m_.put&&(settled_||roomSeen_)&&rounds_==0){
#ifndef MUTANT_SUIT_FIGHTS
        m_.yielded=m_.put;
#endif
        m_.was=AsInGame;m_.put=AsInGame;}
    settled_=true;roomSeen_=false;
#ifndef MUTANT_SUIT_YIELD_FOREVER
    if(m_.yielded!=AsInGame&&want!=m_.yielded)m_.yielded=AsInGame;
#endif
    if(want==AsInGame){
        if(m_.put==AsInGame)return {};
        const int back=m_.was;const bool ours=now_==m_.put;m_=Memory{};
#ifndef MUTANT_SUIT_NOT_BACK
        if(ours&&colour(back)&&back!=now_)return uint8_t(back);
#else
        (void)back;(void)ours;
#endif
        return {};}
    if(want==m_.yielded)return {};
    if(now_==want){if(m_.put!=AsInGame)rounds_=0;return {};}   // the save has it already, or it was put on
#ifndef MUTANT_SUIT_ROUNDS
    if(rounds_>=Rounds)return {};
#endif
    ++rounds_;
#ifndef MUTANT_SUIT_WAS_LOST
    if(m_.put==AsInGame||now_!=m_.put)m_.was=now_;
#else
    m_.was=now_;
#endif
    m_.put=want;return uint8_t(want);}
}
