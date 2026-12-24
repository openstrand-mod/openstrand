#include "whatsnew.h"
namespace launcher::whatsnew {
const char* of(){return "0.8";}
const std::vector<Point>& points(){
    static const std::vector<Point> v{
        {0xE805,"Leap a kilometre","In a job with leaps, hold the jump button, look where you want to go and let go. Press it again as you land and you bound on, further each time."},
        {0xE709,"Vehicles that fly","Jets that push a truck up to 1,600 km/h, wings that fold out, giant wheels, and one truck that changes its shape with M. Races lead through the sky, past launch pads and cannons."},
        {0xEBE8,"Ride the monsters","Climb on the titan, the whale, the lion or the octopus with J, lead it and strike with it. Or one player is the monster."},
        {0xE7B8,"Arms and gear for everyone","Place launchers, rifles, grenades, blood bags or skeletons in a job, and everyone who plays finds their own. They are gone when it is over."},
        {0xEB42,"The floor is tar","The sea of tar covers the ground, rises, or comes after you. The last one standing wins."},
        {0xE740,"One giant against all","Whoever starts the job is up to eight times as large and treads on the others. Or everyone is tiny."},
        {0xE768,"A ready job for each","F6 opens the Strandbox. Under Begin with there is a ready job for each of these: choose one and press Ctrl and Enter."}};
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
