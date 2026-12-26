#include "whatsnew.h"
namespace launcher::whatsnew {
const char* of(){return "0.11";}
const std::vector<Point>& points(){
    static const std::vector<Point> v{
        {0xE774,"Online with everything unlocked","Play online with a ready-made save: the whole map and all the gear. Your own story is put away meanwhile and comes back afterwards."},
        {0xE80F,"A world that remembers you","Your porter level, your home and your crew stay on the server, whatever save you play. Build the home in the Strandbox (F6)."},
        {0xE787,"World events","Every 20 minutes something big begins. Press F11 and sign up: you are taken there. The more of you, the more enemies come."},
        {0xE7C1,"Choose a side","Bridges, the MULEs or The Drowned: each has three quests, one after another, and together you hold the land."},
        {0xE890,"BTs hunt all of you","A BT is in the same place for everybody and goes for whoever it hears. And you see it when a friend is caught."},
        {0xE716,"The same with your friends","Turn on More to play under Host a game: your own server then has the quests, the events and a place to meet, too."}};
    return v;}
std::string series(const std::string& version){
    size_t at=!version.empty()&&version[0]=='v'?1:0;const size_t begin=at;int dots=0;
    for(;at<version.size();++at){if(version[at]=='.'){if(++dots==2)break;}else if(version[at]<'0'||version[at]>'9')break;}
    const auto s=version.substr(begin,at-begin);
    return dots&&s.size()>2&&s.front()!='.'&&s.back()!='.'?s:std::string();}
bool due(const std::string& seen,const std::string& version,bool before){
#ifndef MUTANT_WHATSNEW_FRESH
    if(!before)return false;             // a new player: all of it is new
#else
    (void)before;
#endif
    return series(version)==of()&&series(seen)!=of();}
}
