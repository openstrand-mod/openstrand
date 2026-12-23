#include "whatsnew.h"
namespace launcher::whatsnew {
const char* of(){return "0.7";}
const std::vector<Point>& points(){
    static const std::vector<Point> v{
        {0xE774,"In your own language","German, French, Spanish, Portuguese, Russian, Japanese, Korean and Chinese, in the launcher and in the game. Settings, Language chooses another."},
        {0xE8D4,"Names in your own letters","Your name, the names of jobs and what you search for take letters of any language."},
        {0xE716,"Who is here","F11 shows everyone on the server and what they do. One press sets you down beside them. Del silences or reports somebody."},
        {0xE7B3,"A clear view while you build","The game's own display makes room while you build with F6. H shows every key, + and - change the size of the words."},
        {0xE8C0,"A row in two clicks","Place one thing, hold Ctrl and click where its row ends: a fence, a wall, checkpoints or enemies."},
        {0xE768,"Enemies that find you","In your own jobs they can come after a while, or when BTs catch somebody, ahead on the way. In a match also to everyone but the one who set them off."}};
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
