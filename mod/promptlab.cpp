#include "promptlab.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::promptlab {
namespace {
std::vector<std::string> split(const std::string& t){std::istringstream in(t);std::vector<std::string> w;for(std::string x;in>>x;)w.push_back(x);return w;}
// An unsigned 32-bit number: decimal, or 0x and up to 8 hex digits.
std::optional<uint32_t> number(const std::string& t){
    if(t.size()>2&&t[0]=='0'&&t[1]=='x'){
        if(t.size()>10||t.find_first_not_of("0123456789abcdefABCDEF",2)!=std::string::npos)return std::nullopt;
        return uint32_t(std::stoull(t.substr(2),nullptr,16));}
    if(t.empty()||t.size()>10||t.find_first_not_of("0123456789")!=std::string::npos)return std::nullopt;
    const unsigned long long v=std::stoull(t);if(v>0xffffffffULL)return std::nullopt;return uint32_t(v);}
std::optional<uint32_t> idOf(const std::string& t){const auto v=number(t);if(!v||!*v)return std::nullopt;return v;}
std::optional<double> real(const std::string& t){
    if(t.empty()||t.size()>20||t.find_first_not_of("-+.0123456789eE")!=std::string::npos)return std::nullopt;
    char* end=nullptr;const double v=std::strtod(t.c_str(),&end);if(!end||*end||!std::isfinite(v))return std::nullopt;return v;}
std::optional<Vec3> place3(const std::vector<std::string>& w,size_t at){
    Vec3 p{};
    for(size_t i=0;i<3;++i){const auto v=real(w[at+i]);
#ifndef MUTANT_PROMPTLAB_RANGE
        if(!v||std::fabs(*v)>PlaceMaxM)return std::nullopt;
#else
        if(!v)return std::nullopt;
#endif
        p[i]=*v;}
    return p;}
std::string hex(uint64_t v){char b[24];std::snprintf(b,sizeof b,"0x%llx",static_cast<unsigned long long>(v));return b;}
std::string num(double v){char b[40];std::snprintf(b,sizeof b,"%.3f",v);return b;}
std::string at3(const Vec3& p){return "("+num(p[0])+","+num(p[1])+","+num(p[2])+")";}
bool pointerLike(uint64_t v){return v>=0x10000&&v<0x800000000000ULL;}
// The ids of the game's list; false (and why) when it does not read as a list.
bool readList(const discovery::Sampler& s,uint64_t base,uint64_t& array,uint32_t& count,std::string& why){
    uint64_t G=0;if(!s.read(base+PlayerSystemGlobal,&G,8)||!pointerLike(G)){why="the player system is not readable";return false;}
    int32_t n=0;if(!s.read(G+ListCount,&n,4)||!s.read(G+ListArray,&array,8)){why="the player system's list is not readable";return false;}
    if(n<0||uint32_t(n)>MaxList){why="the list count reads as "+std::to_string(n);return false;}
    if(n&&!pointerLike(array)){why="the list array is not a pointer";return false;}
    count=uint32_t(n);return true;}
bool ids(const discovery::Sampler& s,uint64_t base,std::vector<uint32_t>& out,std::string& why){
    uint64_t array=0;uint32_t n=0;if(!readList(s,base,array,n,why))return false;
    out.clear();for(uint32_t i=0;i<n;++i){uint32_t id=0;if(!s.read(array+uint64_t(i)*RecordSize,&id,4)){why="a record is not readable";return false;}out.push_back(id);}
    return true;}
}

const char* usage(){return "prompt reg ID LABEL ARG4 ARG5 FLAG [X Y Z | body N] [angle DEG] | at ID X Y Z | body N | clear ID | all | dump | follow ID N | off (each then the stamp)";}
std::optional<Command> parse(const std::string& line,const std::string& stamp){
    auto w=split(line);
    if(stamp.empty()||w.size()<3||w[0]!="prompt"||w.back()!=stamp)return std::nullopt;
    w.pop_back();Command c;const std::string& v=w[1];
    if(v=="dump"){if(w.size()!=2)return std::nullopt;c.verb=Verb::Dump;return c;}
    if(v=="clear"){
        if(w.size()!=3)return std::nullopt;
        c.verb=Verb::Clear;
        if(w[2]=="all"){c.all=true;return c;}
        const auto id=idOf(w[2]);if(!id)return std::nullopt;c.id=*id;return c;}
    if(v=="follow"){
        c.verb=Verb::Follow;
        if(w.size()==3&&w[2]=="off"){c.all=true;return c;}
        if(w.size()!=4)return std::nullopt;
        const auto id=idOf(w[2]);const auto n=number(w[3]);if(!id||!n||*n>MaxList)return std::nullopt;
        c.id=*id;c.body=*n;return c;}
    if(v=="at"){
        if(w.size()<4)return std::nullopt;
        c.verb=Verb::At;const auto id=idOf(w[2]);if(!id)return std::nullopt;c.id=*id;
        if(w.size()==5&&w[3]=="body"){const auto n=number(w[4]);if(!n||*n>MaxList)return std::nullopt;c.body=*n;return c;}
        if(w.size()==6){const auto p=place3(w,3);if(!p)return std::nullopt;c.place=*p;return c;}
        return std::nullopt;}
    if(v=="reg"){
        if(w.size()<7)return std::nullopt;
        c.verb=Verb::Reg;
        const auto id=idOf(w[2]),label=number(w[3]),a4=number(w[4]),a5=number(w[5]);
        if(!id||!label||!a4||!a5||(w[6]!="0"&&w[6]!="1"))return std::nullopt;
        c.id=*id;c.label=*label;c.arg4=*a4;c.arg5=*a5;c.flag=w[6]=="1";
        size_t i=7;
        if(i<w.size()&&w[i]=="body"){if(i+1>=w.size())return std::nullopt;const auto n=number(w[i+1]);if(!n||*n>MaxList)return std::nullopt;c.body=*n;i+=2;}
        else if(i<w.size()&&w[i]!="angle"){if(i+3>w.size())return std::nullopt;const auto p=place3(w,i);if(!p)return std::nullopt;c.place=*p;i+=3;}
        if(i<w.size()){
            if(w[i]!="angle"||i+2!=w.size())return std::nullopt;
            const auto d=real(w[i+1]);
#ifndef MUTANT_PROMPTLAB_ANGLE
            if(!d||*d<1||*d>180)return std::nullopt;
#else
            if(!d)return std::nullopt;
#endif
            c.angleDeg=*d;i+=2;}
        if(!c.place&&!c.body)c.body=0;
        return c;}
    return std::nullopt;
}
const char* refusal(const Gate& g){
#ifndef MUTANT_PROMPTLAB_GATE
    if(g.release)return "refused in a release build (lab only)";
#endif
    if(!g.lab)return "needs puppet_probe (the lab's command files)";
    return "";
}

Block makeBlock(const Vec3& place,double angleDeg){
    Block b{};
    for(size_t i=0;i<3;++i)std::memcpy(b.data()+8*i,&place[i],8);
#ifndef MUTANT_PROMPTLAB_BLOCK_ANGLE
    const float rad=float(angleDeg*3.14159265358979323846/180.0);
    std::memcpy(b.data()+BlockAngle,&rad,4);
#else
    const float rad=float(angleDeg);std::memcpy(b.data()+BlockAngle,&rad,4);
#endif
    return b;}

std::string check(const discovery::Sampler& s,uint64_t base){
    uint8_t got[sizeof RegisterBytes]{};
#ifndef MUTANT_PROMPTLAB_PINS
    if(!s.read(base+RegisterRva,got,sizeof RegisterBytes))return "the register export is not readable";
    if(std::memcmp(got,RegisterBytes,sizeof RegisterBytes))return "the register export's bytes differ from build 13300582";
    if(!s.read(base+UnregisterRva,got,sizeof UnregisterBytes))return "the unregister export is not readable";
    if(std::memcmp(got,UnregisterBytes,sizeof UnregisterBytes))return "the unregister export's bytes differ from build 13300582";
#endif
    uint64_t G=0;if(!s.read(base+PlayerSystemGlobal,&G,8)||!pointerLike(G))return "the player system is not there yet";
    return {};
}

std::optional<uint64_t> actionObject(const discovery::Sampler& s,uint64_t base,uint64_t porter,std::string& why){
    if(!porter){why="no porter entity";return std::nullopt;}
    uint64_t C=0,P=0,A=0,vt=0;
    if(!s.read(porter+PorterController,&C,8)||!pointerLike(C)){why="the porter's controller is not readable";return std::nullopt;}
    if(!s.read(C,&vt,8)||vt!=base+ControllerVtable){why="the controller's vtable is not the player controller's";return std::nullopt;}
    if(!s.read(C+ControllerState,&P,8)||!pointerLike(P)){why="the player state is not readable";return std::nullopt;}
    if(!s.read(P,&vt,8)||vt!=base+StateVtable){why="the player state's vtable is not DSPlayerState's";return std::nullopt;}
    if(!s.read(P+StateAction,&A,8)||!pointerLike(A)){why="the player-action object is not readable";return std::nullopt;}
    if(!s.read(A,&vt,8)||vt!=base+ActionVtable){why="the player-action object's vtable is not 0x3d82080";return std::nullopt;}
    return A;}

std::vector<std::string> dumpLines(const discovery::Sampler& s,uint64_t base,uint64_t porter,const std::vector<uint32_t>& mine){
    std::vector<std::string> out;std::string why;uint64_t array=0;uint32_t n=0;
    if(!readList(s,base,array,n,why)){out.push_back("PROMPT dump refused: "+why);return out;}
    out.push_back("PROMPT dump list count="+std::to_string(n)+" array="+hex(array)+(n>MaxDump?" (first "+std::to_string(MaxDump)+" shown)":""));
    for(uint32_t i=0;i<n&&i<MaxDump;++i){
        uint8_t r[RecordSize]{};
        if(!s.read(array+uint64_t(i)*RecordSize,r,RecordSize)){out.push_back("PROMPT rec "+std::to_string(i)+" unreadable");continue;}
        uint32_t id=0,label=0,a4=0,a5=0;float angle=0;double p[3]{};
        std::memcpy(&id,r+RecId,4);std::memcpy(p,r+RecPlace,24);std::memcpy(&angle,r+RecAngle,4);std::memcpy(&label,r+RecLabel,4);std::memcpy(&a4,r+RecArg4,4);std::memcpy(&a5,r+RecArg5,4);
        const bool own=std::find(mine.begin(),mine.end(),id)!=mine.end();
        out.push_back("PROMPT rec "+std::to_string(i)+" id="+std::to_string(id)+(own?" (mine)":"")+" at "+at3({p[0],p[1],p[2]})+" angle="+num(double(angle)*180.0/3.14159265358979323846)+"deg label="+std::to_string(label)+
            " arg4="+std::to_string(a4)+" flag55="+std::to_string(r[RecFlag])+" arg5="+std::to_string(a5));}
    std::string whyNot;const auto A=actionObject(s,base,porter,whyNot);
    if(!A){out.push_back("PROMPT dump action object not reached: "+whyNot+" (the list above is all)");return out;}
    uint64_t rec=0;uint32_t label=0,a4=0,count=0;
    s.read(*A+ActRecord,&rec,8);s.read(*A+ActLabel,&label,4);s.read(*A+ActArg4,&a4,4);s.read(*A+ActSelectCount,&count,4);
    std::string which="none";
    if(rec){which="not in the list";for(uint32_t i=0;i<n;++i)if(array+uint64_t(i)*RecordSize==rec){uint32_t id=0;s.read(rec,&id,4);which="list index "+std::to_string(i)+" id="+std::to_string(id);break;}}
    out.push_back("PROMPT dump action object="+hex(*A)+" selected record="+hex(rec)+" ("+which+") label="+std::to_string(label)+" arg4="+std::to_string(a4)+" selections="+std::to_string(count));
    return out;}

// ---- the Lab ----
std::string Lab::gate(const Frame& f) const {
    if(!bound_||!n_.registerInfo||!n_.unregisterInfo)return n_.unavailable.empty()?"the game's calls are not bound":n_.unavailable;
    if(!f.s)return "no game memory reader";
#ifndef MUTANT_PROMPTLAB_GAME
    if(!f.inWorld||!f.world)return "not in game";
#endif
    const std::string why=check(*f.s,f.base);if(!why.empty())return "function check failed: "+why;
    return {};}
bool Lab::listed(const Frame& f,uint32_t id) const {
    std::vector<uint32_t> v;std::string why;if(!f.s||!ids(*f.s,f.base,v,why))return false;
    return std::find(v.begin(),v.end(),id)!=v.end();}
bool Lab::put(uint32_t id,Rec& r){
    r.block=std::make_unique<Block>(makeBlock(r.place,r.angleDeg));
    n_.registerInfo(r.block.get(),id,r.label,r.arg4,r.arg5,r.flag);return true;}
std::vector<std::string> Lab::drop(const Frame& f,const char* why){
    size_t un=0,n=recs_.size();
    for(auto& [id,r]:recs_){(void)r;
        if(f.inWorld&&f.s&&n_.unregisterInfo&&check(*f.s,f.base).empty()&&listed(f,id)){n_.unregisterInfo(id);++un;}}
    recs_.clear();world_=0;
    return {"PROMPT dropped "+std::to_string(n)+" record(s): "+why+" ("+std::to_string(un)+" unregistered, "+std::to_string(n-un)+" forgotten)"};}

std::vector<std::string> Lab::run(const Command& c,const Frame& f){
    auto refuse=[&](const std::string& verb,const std::string& why){return std::vector<std::string>{"PROMPT "+verb+" refused: "+why};};
    const char* names[]={"reg","at","clear","dump","follow"};const std::string verb=names[size_t(c.verb)];
    if(const std::string why=gate(f);!why.empty())return refuse(verb,why);
    auto bodyAt=[&](uint32_t n,Vec3& out)->std::string{
        if(n>=f.bodies.size())return "no drawn other-player body "+std::to_string(n)+" ("+std::to_string(f.bodies.size())+" drawn)";
        out=f.bodies[n];out[2]+=ChestM;return {};};
    auto placeOf=[&](Vec3& out)->std::string{
        if(c.place){out=*c.place;return {};}
        return bodyAt(c.body.value_or(0),out);};
    if(world_&&f.world!=world_)return drop(f,"the world changed");
    switch(c.verb){
    case Verb::Dump:{std::vector<uint32_t> mine;for(const auto& [id,r]:recs_){(void)r;mine.push_back(id);}return dumpLines(*f.s,f.base,f.porter,mine);}
    case Verb::Reg:{
#ifndef MUTANT_PROMPTLAB_MAX
        if(recs_.size()>=MaxMine)return refuse(verb,"more than "+std::to_string(MaxMine)+" records of the mod's own");
#endif
        if(recs_.count(c.id))return refuse(verb,"id "+std::to_string(c.id)+" is already registered by this tool (use at, or clear it first)");
        if(listed(f,c.id))return refuse(verb,"id "+std::to_string(c.id)+" is already in the game's list (the game ignores a second register)");
        Rec r;r.label=c.label;r.arg4=c.arg4;r.arg5=c.arg5;r.flag=c.flag;r.angleDeg=c.angleDeg;
        if(const std::string why=placeOf(r.place);!why.empty())return refuse(verb,why);
        put(c.id,r);
        if(!listed(f,c.id))return refuse(verb,"the call returned but the id is not in the game's list");
        if(recs_.empty())world_=f.world;
        const std::string line="PROMPT reg ok id="+std::to_string(c.id)+" label="+std::to_string(r.label)+" arg4="+std::to_string(r.arg4)+" arg5="+std::to_string(r.arg5)+" flag="+std::to_string(r.flag)+
            " at "+at3(r.place)+" angle="+num(r.angleDeg)+"deg block="+hex(reinterpret_cast<uintptr_t>(r.block.get()))+" mine="+std::to_string(recs_.size()+1);
        recs_.emplace(c.id,std::move(r));return {line};}
    case Verb::At:{
        auto it=recs_.find(c.id);if(it==recs_.end())return refuse(verb,"id "+std::to_string(c.id)+" is not one this tool made");
        Vec3 p{};if(const std::string why=placeOf(p);!why.empty())return refuse(verb,why);
        n_.unregisterInfo(c.id);it->second.place=p;put(c.id,it->second);
        if(!listed(f,c.id)){recs_.erase(it);return refuse(verb,"after the unregister and register again the id is not in the game's list (record forgotten)");}
        return {"PROMPT at ok id="+std::to_string(c.id)+" now "+at3(p)+" (moved by unregister then register again: the game has no move export)"};}
    case Verb::Clear:{
        if(c.all){size_t n=recs_.size();for(auto& [id,r]:recs_){(void)r;if(listed(f,id))n_.unregisterInfo(id);}recs_.clear();world_=0;
            return {"PROMPT clear all ok: "+std::to_string(n)+" record(s) unregistered"};}
        auto it=recs_.find(c.id);
#ifndef MUTANT_PROMPTLAB_FOREIGN
        if(it==recs_.end())return refuse(verb,"id "+std::to_string(c.id)+" is not one this tool made (the game's own records are never removed)");
#endif
        n_.unregisterInfo(c.id);if(it!=recs_.end())recs_.erase(it);
        if(recs_.empty())world_=0;
        return {"PROMPT clear ok id="+std::to_string(c.id)+(listed(f,c.id)?" (still in the game's list!)":"")};}
    case Verb::Follow:{
        if(c.all){size_t n=0;for(auto& [id,r]:recs_){(void)id;if(r.follow){r.follow.reset();++n;}}return {"PROMPT follow off ok: "+std::to_string(n)+" record(s) stay where they are"};}
        auto it=recs_.find(c.id);if(it==recs_.end())return refuse(verb,"id "+std::to_string(c.id)+" is not one this tool made");
        Vec3 p{};if(const std::string why=bodyAt(*c.body,p);!why.empty())return refuse(verb,why);
        it->second.follow=*c.body;it->second.lost=false;
        return {"PROMPT follow ok id="+std::to_string(c.id)+" body "+std::to_string(*c.body)+" (moved when the body moves "+num(MoveEpsM)+" m)"};}
    }
    return {};}

std::vector<std::string> Lab::frame(const Frame& f){
    if(recs_.empty())return {};
#ifndef MUTANT_PROMPTLAB_WORLD
    if(!f.inWorld||!f.world||f.world!=world_)return drop(f,"the world changed or the game is not in play");
#endif
    std::vector<std::string> out;bool checked=false;
    for(auto& [id,r]:recs_){
        if(!r.follow)continue;
        if(*r.follow>=f.bodies.size()){if(!r.lost){r.lost=true;out.push_back("PROMPT follow id="+std::to_string(id)+": body "+std::to_string(*r.follow)+" is not drawn, the record stays");}continue;}
        r.lost=false;Vec3 p=f.bodies[*r.follow];p[2]+=ChestM;
        const double d=std::sqrt((p[0]-r.place[0])*(p[0]-r.place[0])+(p[1]-r.place[1])*(p[1]-r.place[1])+(p[2]-r.place[2])*(p[2]-r.place[2]));
        if(d<MoveEpsM)continue;
        if(!checked){checked=true;if(f.s&&!check(*f.s,f.base).empty()){auto l=drop(f,"the function check failed");out.insert(out.end(),l.begin(),l.end());return out;}}
        n_.unregisterInfo(id);r.place=p;put(id,r);}
    return out;}

#ifdef _WIN32
Native native(const discovery::Sampler& s){
    Native n;const uint64_t B=s.base;
    n.registerInfo=[B](const Block* b,uint32_t id,uint32_t label,uint32_t a4,uint32_t a5,bool flag){
        reinterpret_cast<void(*)(const void*,uint32_t,uint32_t,uint32_t,uint32_t,uint8_t)>(B+RegisterRva)(b->data(),id,label,a4,a5,flag?1:0);};
    n.unregisterInfo=[B](uint32_t id){reinterpret_cast<void(*)(uint32_t)>(B+UnregisterRva)(id);};
    return n;}
#else
Native native(const discovery::Sampler&){throw std::runtime_error("promptlab needs Windows");}
#endif
}
