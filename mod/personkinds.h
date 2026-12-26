#pragma once
// People a job may place (docs/design/people.md): one of the bodies players can appear as (common/characters.h), standing or sitting there in a pose of the mod's own (acting.h), who may
// be talked to. A pose's name is part of a job's text: one that players have used stays. Header-only and pure.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace mod::personkinds {
inline constexpr const char* Prefix="person:";
inline bool is(const std::string& asset){return asset.rfind(Prefix,0)==0;}
inline std::string key(const std::string& asset){return is(asset)?asset.substr(7):std::string();}
// Of the bodies players may appear as, a job takes the grown ones that have something on.
inline bool dressed(const std::string& key){return key.find("naked")==std::string::npos&&key!="sam_child";}
enum class Pose : uint8_t { Stand,Hips,Folded,Ease,Wave,Point,Think,Salute,Lean,Sit,Ground,Kneel,Lie,Cheer,Dance,Astride };   // Astride: on a trike behind who drives it; no pose of a document
struct Kind { const char* id;const char* title;const char* what; };
inline constexpr Kind Poses[]={
    {"stand","Stands","Their arms at their sides."},{"hips","Hands on hips","As somebody who has been waiting."},{"folded","Arms folded","As somebody who is not convinced yet."},{"ease","At ease","Their hands behind their back."},
    {"wave","Waves a hand","To be seen from afar."},{"point","Points ahead","Turn them, and they point where to go."},{"think","Thinks","A hand on their chin."},{"salute","Salutes","A hand to their brow."},
    {"lean","Leans back","Against a wall or a truck right behind them."},{"sit","Sits","On something about as high as a chair: a crate, a wall. Height puts them on it."},{"ground","Sits on the ground","Their arms on their knees."},{"kneel","Kneels","On one knee."},{"lie","Lies there","On their back."},
    {"cheer","Cheers","Both arms up."},{"dance","Dances","For as long as the job lasts."}};
inline constexpr size_t PoseCount=sizeof Poses/sizeof *Poses;
inline int pose(const std::string& id){for(size_t i=0;i<PoseCount;++i)if(id==Poses[i].id)return int(i);return -1;}   // -1: no such pose
// Who there is in the catalogue: a card each, with all the bodies of it (keys of common/characters.h).
struct Folk { const char* id;const char* title;const char* text;const char* keys; };
inline constexpr Folk Folks[]={
    {"prepper","Prepper","Somebody who lives out here.","prepper prepper_f prepper_f_v01"},{"porter","Porter","On the way, as you are.","porter porter_v01 porter_v02 porter_plain"},
    {"crew","Bridges crew","Members, drivers and captains.","bridges_member bridges_member_v01 bridges_driver bridges_driver_v01 bridges_driver_ntm bridges_captain bridges_captain_v01"},
    {"doctor","Doctor","Doctors and medics.","doctor doctor_f medic medic_v01"},{"security","Security","Guards and security police.","guard guard_fbk security security_v01 security_v02 security_v02b security_v03 security_v04"},
    {"terrorist","Demens","This one only talks.","demens demens_v01"},{"trooper","Soldier","From three old wars.","soldier_ww1 soldier_ww1_v02 soldier_ww1_v03 soldier_ww1_v04 soldier_ww2 soldier_ww2_v01 soldier_ww2_v02 soldier_ww2_v03 soldier_ww2_v04 soldier_vietnam"},
    {"sam","Another Sam","In other clothes than yours.","sam_wear sam_private sam_private_v01 sam_mule sam_mule_flutter"},
    {"fragile","Fragile","Of Fragile Express.","fragile fragile_v01 fragile_suit fragile_aged"},{"deadman","Deadman","He looks after your body.","deadman deadman_lab deadman_wet deadman_v01 deadman_v02"},{"heartman","Heartman","Back in three minutes.","heartman"},
    {"mama","Mama","She keeps the machines running.","mama mama_v01"},{"lockne","Lockne","Mama's sister.","lockne lockne_ben"},{"diehardman","Die-Hardman","The man behind the mask.","diehardman diehardman_fbk"},
    {"amelie","Amelie","She waits on the far coast.","amelie amelie_red amelie_wet amelie_v02 amelie_bridget"},{"bridget","Bridget","The last president.","bridget bridget_young"},{"lisa","Lisa","Somebody from before.","lisa"},
    {"cliff","Cliff","A soldier who is looking for somebody.","cliff cliff_fbk cliff_vietnam cliff_tar"},{"higgs","Higgs","The man in the golden mask.","higgs higgs_porter higgs_tar higgs_amelie"}};
inline std::vector<std::string> bodies(const Folk& f){std::vector<std::string> v;std::string s=f.keys;for(size_t at=0;at<s.size();){const size_t e=std::min(s.find(' ',at),s.size());v.push_back(std::string(Prefix)+s.substr(at,e-at));at=e+1;}return v;}
inline const Folk* folk(const std::string& asset){for(auto& f:Folks)for(auto& b:bodies(f))if(b==asset)return &f;return nullptr;}   // of whom that body is one
// Who does not duck when enemies are near: those who fight themselves. `dead`: BTs, whom everybody else is afraid of.
inline bool brave(const std::string& asset,bool dead){
    const auto* f=folk(asset);const std::string id=f?f->id:"";if(id=="terrorist"||id=="trooper"||id=="cliff"||id=="higgs")return true;
    return !dead&&(id=="security"||key(asset).rfind("sam_mule",0)==0);}
constexpr size_t PeopleMax=40,LinesMax=8,LineMax=240,AnswersMax=3,AnswerMax=48,CallMax=60;     // in a job; what one says, one after another; what one can say back; what they call out to whoever comes near
constexpr unsigned There=unsigned(AnswersMax)+1;                                            // beside their answers, for what follows: once they have come to where the job wants them, or to the end of their way
constexpr double TalkMetres=2.6,CallMetres=14;                                             // so near one can talk to them; so near they call
// What one of them has to say. The last line is the question when there are answers.
// opens: a shelf of the list "Something to play" (finder.h) that opens once they were heard out, or by the first answer: whoever stands in a hub sends people on their way with it.
struct Talk { std::vector<std::string> lines,answers;std::string call,opens;bool any() const {return !lines.empty();}bool operator==(const Talk& o) const {return lines==o.lines&&answers==o.answers&&call==o.call&&opens==o.opens;} };
struct Shelf { const char* id;const char* title; };
inline constexpr Shelf Shelves[]={{"now","Right now"},{"people","Who is here"},{"matches","Matches"},{"deliveries","Deliveries and races"},{"fights","Fights"},{"all","Everything"},{"homes","Homes"},{"porters","Porters"},{"crews","Crews"}};   // in the order of the finder's
inline int shelf(const std::string& id){int n=0;for(auto& s:Shelves){if(id==s.id)return n;++n;}return -1;}
}
