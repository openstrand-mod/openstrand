#include "whatsnew.h"
namespace launcher::whatsnew {
const char* of(){return "0.12";}
const std::vector<Point>& points(){
    static const std::vector<Point> v{
        {0xE71B,"Friends join through Steam","Everyone has the game on Steam? Your friends come in from any home: no router to set, nothing else to install. Press Host a game and send the invite."},
        {0xE716,"The group plays one story","Friends finished orders without you? Go on from their save and keep your own gear. The host's PC is off? Play on alone: your orders reach the group later."},
        {0xE700,"One menu for your group","Tap F4, or press both sticks: what happened while you were away, everyone's cargo, the story and the settings. Lost things can be fetched back there."},
        {0xE7B8,"A ruined package is not the end","When a story package breaks, the order goes on. Open any terminal: there you get a new one."},
        {0xE77B,"You stay your character","Whoever plays as Higgs, Fragile or another character now also sees them in the menus and at terminals, with the cargo inside the backpack."},
        {0xE790,"Sam's suit in your colour","All 17 colours of the private room, gold and silver too, from the start of the story. Choose one under Group settings or in the group menu."},
        {0xE897,"First time here?","The first page and F1 show step by step how to play with friends. No earlier knowledge needed."}};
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
