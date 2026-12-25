#include "whatsnew.h"
namespace launcher::whatsnew {
const char* of(){return "0.10";}
const std::vector<Point>& points(){
    static const std::vector<Point> v{
        {0xE8AB,"Portals","Place two rings: whoever goes into the one comes out of the other, as fast as they went in. A fall becomes a shot across the plain."},
        {0xE71B,"Strands to swing on","Leap, press the jump key again in the air and hold it: a strand catches what hangs over your way, and you swing from one to the next."},
        {0xE716,"Catch me, and hide and seek","Whoever starts it catches, the others run or hide. Every second in which you are free is a point."},
        {0xE7AD,"Trains, ferries, a flying ship","Any piece of the scenery goes along a route you draw, and you ride on it. The freighter is 240 metres long, and you can walk about on deck."},
        {0xE805,"A truck that needs company","Big Blue only rolls while one of you walks beside it, and never while an enemy does. Three camps lie on its way."},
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
