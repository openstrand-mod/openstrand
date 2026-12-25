#include "whatsnew.h"
namespace launcher::whatsnew {
const char* of(){return "0.9";}
const std::vector<Point>& points(){
    static const std::vector<Point> v{
        {0xE77B,"Somebody to talk to","Place people in your jobs, write what they say and up to three answers. Enemies, a gate or the end of the job can depend on the answer."},
        {0xE722,"Scenes like in a film","Place a camera where you fly, and everybody sees what you saw: with words under it, on the move, as an opening or in the middle of the job."},
        {0xE708,"Night, and lamps that shine","Dawn, evening, a blue night or pitch dark, for the whole job or from one place on. Street lamps light what stands near them."},
        {0xF272,"Shoot-outs and stolen crates","Two sides, a base for each, and points for a knock-out or for the crate of the others. Only for players who chose such a job."},
        {0xE7AD,"Scenery that moves","Platforms and lifts carry you, gates open, beams throw you off. Whoever falls is back at the last checkpoint."},
        {0xE734,"Things to pick up","Crystals to collect, and what makes you leap, run, grow or keeps you unhurt for a while. A gate can open once the blue ones are found."},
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
