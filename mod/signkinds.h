#pragma once
// Signs of a job (jobs.h Object::sign, asset "sign"): words that stand in the world. What of them is in the document, and its limits (docs/design/signs.md). Header-only and pure.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace mod::signkinds {
inline constexpr const char* Asset="sign";
constexpr size_t TextMax=80,LinesMost=3,Most=100;                               // characters; lines; signs in a job
inline constexpr const char* Fresh="Write on me";                               // what stands on a new one
constexpr unsigned SizeMin=1,SizeMax=100,SizeDefault=5;                         // how high a letter is, decimetres
constexpr int LiftDefault=25,LiftMax=2000;                                      // decimetres over the ground
enum class Look : uint8_t { Light, Board, Arrow };
struct Kind { Look look;const char* id;const char* title;const char* what; };
inline constexpr Kind Looks[]={
    {Look::Light,"light","Letters of light","They float there by themselves."},
    {Look::Board,"board","A board","Dark, with an edge of light: to be read in front of anything."},
    {Look::Arrow,"arrow","An arrow","Under the words, and it runs the way it is turned."}};
struct Tint { const char* id;const char* title;uint32_t color; };
inline constexpr Tint Tints[]={{"blue","Blue",0xfff2c98a},{"white","White",0xfff4f4f0},{"gold","Gold",0xff62c8ff},{"green","Green",0xff8ee07e},{"red","Red",0xff6a6aff},{"violet","Violet",0xffff96c8}};
inline int look(const std::string& id){for(size_t i=0;i<sizeof Looks/sizeof *Looks;++i)if(id==Looks[i].id)return int(i);return -1;}
inline int tint(const std::string& id){for(size_t i=0;i<sizeof Tints/sizeof *Tints;++i)if(id==Tints[i].id)return int(i);return -1;}
struct Sign {
    std::string text;Look look=Look::Light;unsigned tint=0,size=SizeDefault;bool turns=true;                       // turns: to whoever looks; else it stands by the object's yaw
    bool operator==(const Sign& o) const {return text==o.text&&look==o.look&&tint==o.tint&&size==o.size&&turns==o.turns;} };
// Its lines: what stands between the bars, without the spaces around them; empty ones are left out.
inline std::vector<std::string> lines(const std::string& text){
    std::vector<std::string> v(1);for(char c:text)if(c=='|'){if(v.size()<LinesMost)v.emplace_back();else v.back()+=' ';}else v.back()+=c;
    std::vector<std::string> out;for(auto& s:v){const auto a=s.find_first_not_of(' '),b=s.find_last_not_of(' ');if(a!=std::string::npos)out.push_back(s.substr(a,b-a+1));}
    return out;}
// Words in square brackets that say what is true right now, on whoever's screen: a board in a hub. What a name stands for says the finder (finder.h, board); one nobody knows stays as it is written.
inline constexpr const char* Live[]={"next event","porters of the week","the sides","the land","the crews","players here","the goal"};
template<class Said> std::string filled(const std::string& text,Said&& said){
    std::string out=text;for(const char* k:Live){const std::string key=std::string("[")+k+"]";const auto at=out.find(key);if(at!=std::string::npos)out.replace(at,key.size(),said(std::string(k)));}
    return out;}
// The same in what somebody says: a board's lines one after another, without the end of a sentence twice.
template<class Said> std::string spoken(const std::string& text,Said&& said){
    return filled(text,[&](const std::string& what){std::string out;for(auto& l:lines(said(what)))out+=(out.empty()?"":", ")+l;while(!out.empty()&&out.back()=='.')out.pop_back();return out;});}
inline bool live(const std::string& text){for(const char* k:Live)if(text.find(std::string("[")+k+"]")!=std::string::npos)return true;return false;}
// From how far it can still be read, metres: letters of half a metre from 200 m.
inline double far(unsigned size){return 60+double(size)*28;}
}
