#include "promptlab.h"
#include <chrono>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <atomic>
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
std::string num(double v){if(v==0)v=0;char b[40];std::snprintf(b,sizeof b,"%.3f",v);return b;}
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
// The index and address of the record with this id in the game's list.
bool findRecord(const discovery::Sampler& s,uint64_t base,uint32_t id,uint64_t& at,uint32_t& index,std::string& why){
    uint64_t array=0;uint32_t n=0;if(!readList(s,base,array,n,why))return false;
    for(uint32_t i=0;i<n;++i){uint32_t v=0;if(!s.read(array+uint64_t(i)*RecordSize,&v,4)){why="a record is not readable";return false;}
        if(v==id){at=array+uint64_t(i)*RecordSize;index=i;return true;}}
    why="id "+std::to_string(id)+" is not in the game's list";return false;}
template<class T> std::optional<T> rd(const discovery::Sampler& s,uint64_t a){T v{};if(!a||!s.read(a,&v,sizeof v))return std::nullopt;return v;}
std::optional<uint64_t> ptrAt(const discovery::Sampler& s,uint64_t a){const auto v=rd<uint64_t>(s,a);if(!v||!pointerLike(*v))return std::nullopt;return v;}
#ifndef MUTANT_PROMPTLAB_UNKNOWN
std::string un(const std::optional<uint32_t>& v){return v?std::to_string(*v):"unknown";}
#else
std::string un(const std::optional<uint32_t>& v){return std::to_string(v.value_or(0));}
#endif
std::string hx(const std::optional<uint32_t>& v){return v?hex(*v):"unknown";}
const char* tri(int v){return v>0?"pass":v<0?"unknown":"FAIL";}   // 1 pass, 0 fail, -1 unknown
const double Pi=3.14159265358979323846;
}

float selectorHeading(float fx,float fy){
#ifndef MUTANT_PROMPTLAB_HEADING
    return std::atan2(-fx,fy);
#else
    return std::atan2(fx,fy);
#endif
}
float selectorAngle(double ex,double ey,float fx,float fy,double rx,double ry){
    const float dx=float(rx-ex),dy=float(ry-ey);
    float a=std::atan2(-dx,dy)-selectorHeading(fx,fy);
    const float twoPi=float(2*Pi),pi=float(Pi);
    a=std::fmod(a,twoPi);
#ifndef MUTANT_PROMPTLAB_WRAP
    if(a>pi)a-=twoPi;else if(a<-pi)a+=twoPi;
#endif
    return a<0?-a:a;}
uint32_t mapLabel(const uint32_t* table,size_t n,uint32_t label){
    for(size_t i=0;i<n;++i)if(table[i]==label)return uint32_t(i);
    return 0;}
Arbitration arbitrate(const std::vector<PadEntry>& d,uint32_t slot,uint32_t mapped){
    Arbitration r;
    if(slot>=d.size()){r.why="slot "+std::to_string(slot)+" is outside the "+std::to_string(d.size())+" pad entries";return r;}
    if(!d[slot].active){r.accept=true;r.why="the slot's entry is inactive (accepted)";return r;}
    if(d[slot].action==0x24){r.accept=true;r.why="the slot's entry is action 0x24 (accepted)";return r;}
#ifndef MUTANT_PROMPTLAB_ARB
    for(size_t i=0;i<d.size();++i)if(d[i].action==int32_t(mapped)){r.first=int(i);break;}
#else
    for(size_t i=0;i<d.size();++i)if(d[i].action==int32_t(mapped)&&d[i].active){r.first=int(i);break;}
#endif
    if(r.first<0){r.why="no entry holds action "+std::to_string(mapped)+" (rejected)";return r;}
    r.accept=d[size_t(r.first)].active!=0;
    r.why="the first entry holding action "+std::to_string(mapped)+" is "+std::to_string(r.first)+(r.accept?", active (accepted)":", inactive (rejected)");
    return r;}

std::string validateRow(uint32_t label,uint32_t function){
#ifndef MUTANT_PROMPTLAB_ROW_LABEL
    if(label>MaxLabel||label==SkipLabel)return "label "+hex(label)+" is not in the game's label table (0..0xe8 except 0xbc)";
#endif
#ifndef MUTANT_PROMPTLAB_ROW_FUNCTION
    if(function>MaxFunction)return "function "+hex(function)+" is not an EDSFunction (0..0x14a)";
#endif
    return {};}
std::optional<RowText> rowText(const std::string& h){
    RowText t{};
    if(h.size()%4||h.size()>4*MaxRowText||h.find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos)return std::nullopt;
    for(size_t i=0;i<h.size()/4;++i)t[i]=uint16_t(std::stoul(h.substr(4*i,4),nullptr,16));
#ifndef MUTANT_PROMPTLAB_TEXT_UTF16
    for(size_t i=0;i<h.size()/4;++i){
        const uint16_t u=t[i];
        if(!u||(u<0x20&&u!=0xa)||u==0x7f)return std::nullopt;
        if(u>=0xd800&&u<=0xdbff){if(++i>=h.size()/4||t[i]<0xdc00||t[i]>0xdfff)return std::nullopt;}
        else if(u>=0xdc00&&u<=0xdfff)return std::nullopt;
    }
#endif
    return t;}
std::optional<uint32_t> rowKey(uint32_t vk){
#ifndef MUTANT_PROMPTLAB_KEY_DOMAIN
    if(vk==0x48)return 0x6b;
#else
    if(vk==0x48)return vk;
#endif
    return std::nullopt;}
std::string validate(const Command& c){
    if(c.verb==Verb::Row)return c.row==RowMode::Show||c.row==RowMode::Add?validateRow(c.label,c.function):std::string();
    if(c.verb!=Verb::Reg)return {};
#ifndef MUTANT_PROMPTLAB_SPECIAL
    if(c.id==SpecialId)return "id 0x265fb434 is the game's own cargo registration: the selector hands it to cargo code that faults without a cargo object (never registered)";
#endif
#ifndef MUTANT_PROMPTLAB_SLOT
    if(c.slot>=MaxSlot)return "slot "+hex(c.slot)+" is not a pad-action slot (0..0x49): the game indexes its pad entries with it unchecked";
#endif
#ifndef MUTANT_PROMPTLAB_LABEL
    if(c.label>MaxLabel||c.label==SkipLabel)return "label "+hex(c.label)+" is not in the game's label table (0..0xe8 except 0xbc)";
#endif
    return {};}

const char* usage(){return "prompt reg ID SLOT LABEL ARG5 FLAG [X Y Z | body N] [angle DEG] | at ID X Y Z | body N | clear ID | all | dump | follow ID N | off | gates | project ID | row LABEL FUNCTION [body N RANGE] | row add LABEL FUNCTION | row off | row dump | row text [N] [UTF16HEX] | row key VK | row glyph N off|on | row elements | row keycaps (each then the stamp)";}
std::optional<Command> parse(const std::string& line,const std::string& stamp){
    auto w=split(line);
    if(stamp.empty()||w.size()<3||w[0]!="prompt"||w.back()!=stamp)return std::nullopt;
    w.pop_back();Command c;const std::string& v=w[1];
    if(v=="dump"){if(w.size()!=2)return std::nullopt;c.verb=Verb::Dump;return c;}
    if(v=="gates"){if(w.size()!=2)return std::nullopt;c.verb=Verb::Gates;return c;}
    if(v=="row"){
        c.verb=Verb::Row;
        if(w.size()==3&&w[2]=="off"){c.row=RowMode::Off;return c;}
        if(w.size()==3&&w[2]=="dump"){c.row=RowMode::Dump;return c;}
        if(w.size()==3&&w[2]=="elements"){c.row=RowMode::Elements;return c;}
        if(w.size()==3&&w[2]=="keycaps"){c.row=RowMode::Keycaps;return c;}
        if(w.size()==5&&w[2]=="glyph"){
            const auto index=number(w[3]);if(!index||*index>1||(w[4]!="off"&&w[4]!="on"))return std::nullopt;
            c.row=RowMode::Glyph;c.rowIndex=*index;c.glyphOff=w[4]=="off";return c;}
        if(w.size()>=3&&w.size()<=5&&w[2]=="text"){
            size_t payload=3;
            if(w.size()==5||(w.size()==4&&(w[3]=="0"||w[3]=="1"))){
                auto index=number(w[3]);if(!index||*index>1)return std::nullopt;c.rowIndex=*index;payload=4;}
            auto t=rowText(w.size()>payload?w[payload]:"");if(!t)return std::nullopt;c.row=RowMode::Text;c.text=*t;return c;}
        if(w.size()==4&&w[2]=="key"){
            auto vk=number(w[3]);if(!vk||!rowKey(*vk))return std::nullopt;c.row=RowMode::Key;c.vk=*vk;return c;}
        if(w.size()==5&&w[2]=="add"){
            auto label=number(w[3]),function=number(w[4]);if(!label||!function)return std::nullopt;
            c.row=RowMode::Add;c.label=*label;c.function=*function;return c;}
        if(w.size()!=4&&w.size()!=7)return std::nullopt;
        const auto label=number(w[2]),function=number(w[3]);if(!label||!function)return std::nullopt;
        c.label=*label;c.function=*function;
        if(w.size()==7){
            if(w[4]!="body")return std::nullopt;
            const auto n=number(w[5]);const auto r=real(w[6]);
#ifndef MUTANT_PROMPTLAB_ROW_RANGE
            if(!n||*n>MaxList||!r||*r<=0||*r>MaxRangeM)return std::nullopt;
#else
            if(!n||*n>MaxList||!r)return std::nullopt;
#endif
            c.body=*n;c.range=*r;}
        return c;}
    if(v=="project"){if(w.size()!=3)return std::nullopt;c.verb=Verb::Project;const auto id=idOf(w[2]);if(!id)return std::nullopt;c.id=*id;return c;}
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
        const auto id=idOf(w[2]),slot=number(w[3]),label=number(w[4]),a5=number(w[5]);
        if(!id||!slot||!label||!a5||(w[6]!="0"&&w[6]!="1"))return std::nullopt;
        c.id=*id;c.slot=*slot;c.label=*label;c.arg5=*a5;c.flag=w[6]=="1";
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

std::string checkProject(const discovery::Sampler& s,uint64_t base){
#ifndef MUTANT_PROMPTLAB_PROJECT_PIN
    uint8_t got[sizeof ProjectBytes]{};
    if(!s.read(base+ProjectRva,got,sizeof got))return "the projection gate is not readable";
    if(std::memcmp(got,ProjectBytes,sizeof got))return "the projection gate's bytes differ from build 13300582";
#else
    (void)s;(void)base;
#endif
    return {};}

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
        uint32_t id=0,slot=0,label=0,a5=0;float angle=0,limit=0;double p[3]{};
        std::memcpy(&id,r+RecId,4);std::memcpy(p,r+RecPlace,24);std::memcpy(&angle,r+RecAngle,4);std::memcpy(&slot,r+RecSlot,4);std::memcpy(&label,r+RecLabel,4);std::memcpy(&limit,r+RecLimit,4);std::memcpy(&a5,r+RecArg5,4);
        const bool own=std::find(mine.begin(),mine.end(),id)!=mine.end();
        out.push_back("PROMPT rec "+std::to_string(i)+" id="+std::to_string(id)+(own?" (mine)":"")+" at "+at3({p[0],p[1],p[2]})+" copied-angle="+num(double(angle)*180.0/Pi)+"deg limit="+num(double(limit)*180.0/Pi)+"deg slot="+std::to_string(slot)+" label="+std::to_string(label)+
            " flag55="+std::to_string(r[RecFlag])+" arg5="+std::to_string(a5));}
    std::string whyNot;const auto A=actionObject(s,base,porter,whyNot);
    if(!A){out.push_back("PROMPT dump action object not reached: "+whyNot+" (the list above is all)");return out;}
    uint64_t rec=0;uint32_t slot=0,action=0,count=0;
    s.read(*A+ActRecord,&rec,8);s.read(*A+ActSlot,&slot,4);s.read(*A+ActAction,&action,4);s.read(*A+ActSelectCount,&count,4);
    std::string which="none";
    if(rec){which="not in the list";for(uint32_t i=0;i<n;++i)if(array+uint64_t(i)*RecordSize==rec){uint32_t id=0;s.read(rec,&id,4);which="list index "+std::to_string(i)+" id="+std::to_string(id);break;}}
    out.push_back("PROMPT dump action object="+hex(*A)+" selected record="+hex(rec)+" ("+which+") slot="+std::to_string(slot)+" action="+std::to_string(action)+" selections="+std::to_string(count));
    return out;}

// ---- gates ----
std::vector<std::string> gatesLines(const discovery::Sampler& s,uint64_t base,uint64_t porter,const std::vector<uint32_t>& mine){
    std::vector<std::string> out;std::string why;
    const auto A=actionObject(s,base,porter,why);
    if(!A){out.push_back("PROMPT gates refused: action object not reached: "+why);return out;}
    const uint64_t S=*A;
    {const auto rec=rd<uint64_t>(s,S+ActRecord);const auto slot=rd<uint32_t>(s,S+ActSlot),action=rd<uint32_t>(s,S+ActAction),count=rd<uint32_t>(s,S+ActSelectCount);
     out.push_back("PROMPT gates object S="+hex(S)+" selected="+(rec?hex(*rec):std::string("unknown"))+" slot="+un(slot)+" action="+un(action)+" counter="+hx(count));}
    // steps 1 and 2: the controller and the context
    const auto C=ptrAt(s,S+ActController),B=ptrAt(s,S+ActContextHolder);
    std::optional<uint32_t> st,mode;if(C){st=rd<uint32_t>(s,*C+CtlState);mode=rd<uint32_t>(s,*C+CtlMode);}
    const auto vRaw=B?rd<uint64_t>(s,*B+HolderContext):std::nullopt;
    const bool vNull=vRaw&&*vRaw==0;
    const bool haveV=vRaw&&pointerLike(*vRaw);const uint64_t Vp=haveV?*vRaw:0;
    std::optional<uint32_t> vstate,vflags;if(haveV){vstate=rd<uint32_t>(s,Vp+CtxState);vflags=rd<uint32_t>(s,Vp+CtxFlags);}
    out.push_back("PROMPT gates controller C="+(C?hex(*C):std::string("unknown"))+" +54b8="+un(st)+" (step 1 needs 1: "+tri(st?*st==1:-1)+") +54bc="+un(mode)+" (step 2 needs 0 or 3, or the context bit)");
    const int ctxBit=!B?-1:vNull?0:!haveV?-1:!vflags?-1:((*vflags&CtxBit)?1:0);
    const int step2=(mode&&(*mode==0||*mode==3))?1:ctxBit==1?1:(!mode||ctxBit<0)?-1:0;
    out.push_back("PROMPT gates context B="+(B?hex(*B):std::string("unknown"))+" ctx=*(B+428)="+(haveV?hex(Vp):vNull?std::string("0x0"):std::string("unknown"))+" +37c="+hx(vstate)+" +5b8="+hx(vflags)+" bit400000="+(ctxBit<0?"unknown":ctxBit?"set":"clear")+" (step 2 overall: "+tri(step2)+")");
    // step 9's first part: the player system's context list
    uint64_t G=0;const bool haveG=s.read(base+PlayerSystemGlobal,&G,8)&&pointerLike(G);
    const auto cn=haveG?rd<int32_t>(s,G+PlayerCtxCount):std::nullopt;const auto ca=haveG?ptrAt(s,G+PlayerCtxArray):std::nullopt;
    std::string items;int has1c=-1;
    if(!cn||*cn<0||*cn>int32_t(MaxList)||(*cn>0&&!ca)){items=" (the list is not readable)";}
    else{
        has1c=0;bool unknownEntry=false;
        for(int32_t i=0;i<*cn;++i){
            const auto e=ptrAt(s,*ca+uint64_t(i)*8);const auto k=e?rd<uint8_t>(s,*e+CtxEntryKind):std::nullopt;
            if(!k){unknownEntry=true;if(size_t(i)<MaxCtx)items+=" ??";continue;}
            if(*k==CtxWant)has1c=1;
            if(size_t(i)<MaxCtx){char b[8];std::snprintf(b,sizeof b," %02x",*k);items+=b;}}
        if(*cn>int32_t(MaxCtx))items+=" (first 16 of "+std::to_string(*cn)+")";
        if(has1c==0&&unknownEntry)has1c=-1;}
    const int needs=vNull?0:(!haveV||!vstate)?-1:(*vstate!=0?1:0);
    out.push_back("PROMPT gates contextlist count="+(cn?std::to_string(*cn):std::string("unknown"))+" +f0 bytes:"+(items.empty()?" none":items)+" entry-0x1c="+(has1c<0?"unknown":has1c?"yes":"no")+
        " (step 9 needs one only when ctx+37c != 0: "+(needs<0?"unknown":needs?"needed":"not needed")+(needs==1&&has1c==0?", MISSING: rejects":"")+")");
    // step 4: the cooldown
    {const auto cd=rd<float>(s,S+ActCooldown);
     out.push_back("PROMPT gates cooldown +c24="+(cd?num(double(*cd)):std::string("unknown"))+(cd&&*cd>0?" (>0: the selector returns without rescanning)":""));}
    // the porter
    const auto E=ptrAt(s,S+ActPorterEntity);
    double ep[3]{};float ef[3]{};bool epOk=false,efOk=false;
    if(E){epOk=s.read(*E+EntPos,ep,sizeof ep);efOk=s.read(*E+EntFwd,ef,sizeof ef);}
    epOk=epOk&&std::isfinite(ep[0])&&std::isfinite(ep[1])&&std::isfinite(ep[2]);efOk=efOk&&std::isfinite(ef[0])&&std::isfinite(ef[1])&&std::isfinite(ef[2]);
    out.push_back("PROMPT gates porter E="+(E?hex(*E):std::string("unknown"))+" pos="+(epOk?at3({ep[0],ep[1],ep[2]}):std::string("unknown"))+" fwd="+(efOk?at3({double(ef[0]),double(ef[1]),double(ef[2])}):std::string("unknown"))+
        " heading="+(efOk?num(double(selectorHeading(ef[0],ef[1]))*180.0/Pi)+"deg":std::string("unknown")));
    // the pad: P, the 0x4a entries and the label table
    const auto P=ptrAt(s,S+ActPad);
    std::vector<PadEntry> D;bool dOk=false;uint32_t table[PadTableLen]{};bool tOk=false;
    if(P){
        dOk=true;for(size_t k=0;k<PadCount;++k){uint8_t e[8]{};if(!s.read(*P+PadEntries+PadEntrySize*k,e,sizeof e)){dOk=false;break;}PadEntry d;std::memcpy(&d.action,e,4);d.active=e[5];D.push_back(d);}
        tOk=s.read(*P+PadTable,table,sizeof table);}
    // each record of the mod's own
    for(const uint32_t id:mine){
        uint64_t at=0;uint32_t idx=0;std::string w;
        if(!findRecord(s,base,id,at,idx,w)){out.push_back("PROMPT gates rec id="+std::to_string(id)+" not read: "+w);continue;}
        uint8_t r[RecordSize]{};if(!s.read(at,r,RecordSize)){out.push_back("PROMPT gates rec id="+std::to_string(id)+" not readable");continue;}
        double rp[3]{};uint32_t slot=0,label=0;float limit=0;std::memcpy(rp,r+RecPlace,24);std::memcpy(&slot,r+RecSlot,4);std::memcpy(&label,r+RecLabel,4);std::memcpy(&limit,r+RecLimit,4);
        const bool rpOk=std::isfinite(rp[0])&&std::isfinite(rp[1])&&std::isfinite(rp[2]);
        std::string line="PROMPT gates rec id="+std::to_string(id)+" index="+std::to_string(idx)+" limit="+num(double(limit)*180.0/Pi)+"deg";
        if(epOk&&efOk&&rpOk){
            const float ang=selectorAngle(ep[0],ep[1],ef[0],ef[1],rp[0],rp[1]);
            const double h=std::fabs(rp[2]-ep[2]);
            const float fx=float(rp[0]-ep[0]),fy=float(rp[1]-ep[1]),fz=float(rp[2]-ep[2]);
            line+=" angle="+num(double(ang)*180.0/Pi)+"deg ("+tri(ang<=limit?1:0)+") height="+num(h)+" m ("+tri(h<=HeightLimitM?1:0)+" at "+num(HeightLimitM)+") dist="+num(std::sqrt(double(fx*fx+fy*fy+fz*fz)))+" m";}
        else line+=" angle=unknown height=unknown (the porter's or the record's place is not readable)";
        out.push_back(line);
        std::string arb="PROMPT gates arb id="+std::to_string(id)+" slot="+std::to_string(slot)+" label="+std::to_string(label);
        if(slot>=MaxSlot||label>MaxLabel||label==SkipLabel)arb+=" (outside the valid ranges: the game would index unchecked)";
        if(!dOk||!tOk||slot>=MaxSlot){arb+=" D="+std::string(P?"not readable":"unknown")+" (step 10 unknown)";out.push_back(arb);continue;}
        const uint32_t mapped=mapLabel(table,PadTableLen,label);
        const auto a=arbitrate(D,slot,mapped);
        arb+=" D(slot)+0="+std::to_string(D[slot].action)+" +5="+std::to_string(D[slot].active)+" mapped="+std::to_string(mapped);
        if(a.first>=0)arb+=" first-match="+std::to_string(a.first)+" +5="+std::to_string(D[size_t(a.first)].active);
        arb+=std::string(" step 10: ")+(a.accept?"pass":"FAIL")+" ("+a.why+")";
        out.push_back(arb);}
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
std::string Lab::put(const Frame& f,uint32_t id,Rec& r){
    r.block=std::make_unique<Block>(makeBlock(r.place,DefaultAngleDeg));
    n_.registerInfo(r.block.get(),id,r.slot,r.label,r.arg5,r.flag);
    if(std::fabs(r.angleDeg-DefaultAngleDeg)<1e-9)return {};     // the registration's own 45 degrees stand
    // The selector's limit is the game's record +0x50: write it into the record the list holds for this id, found again now.
    uint64_t at=0;uint32_t idx=0;std::string why;
    if(!f.s||!findRecord(*f.s,f.base,id,at,idx,why))return "the cone could not be written: "+(f.s?why:std::string("no game memory reader"));
    if(!n_.writeF32)return "the cone could not be written: no writer";
#ifndef MUTANT_PROMPTLAB_LIMIT
    const uint64_t where=at+RecLimit;
#else
    const uint64_t where=at+RecAngle;
#endif
    if(!n_.writeF32(where,float(r.angleDeg*Pi/180.0)))return "the cone could not be written: the record's memory is not writable";
    return {};}
std::vector<std::string> Lab::drop(const Frame& f,const char* why){
    size_t un=0,n=recs_.size();
    for(auto& [id,r]:recs_){(void)r;
        if(f.inWorld&&f.s&&n_.unregisterInfo&&check(*f.s,f.base).empty()&&listed(f,id)){n_.unregisterInfo(id);++un;}}
    recs_.clear();world_=0;
    return {"PROMPT dropped "+std::to_string(n)+" record(s): "+why+" ("+std::to_string(un)+" unregistered, "+std::to_string(n-un)+" forgotten)"};}

std::vector<std::string> Lab::run(const Command& c,const Frame& f){
    auto refuse=[&](const std::string& verb,const std::string& why){return std::vector<std::string>{"PROMPT "+verb+" refused: "+why};};
    const char* names[]={"reg","at","clear","dump","follow","gates","project","row"};const std::string verb=names[size_t(c.verb)];
    if(const std::string why=validate(c);!why.empty())return refuse(verb,why);
    if(c.verb==Verb::Row)return refuse(verb,"the row verb is run by the row lab, not the registration lab");
    if(c.verb==Verb::Gates){   // read only: no function pins, no bound calls
        if(!f.s)return refuse(verb,"no game memory reader");
        if(!f.inWorld||!f.world)return refuse(verb,"not in game");
        std::vector<uint32_t> mine;for(const auto& [id,r]:recs_){(void)r;mine.push_back(id);}
        return gatesLines(*f.s,f.base,f.porter,mine);}
    if(const std::string why=gate(f);!why.empty())return refuse(verb,why);
    auto bodyAt=[&](uint32_t n,Vec3& out)->std::string{
        if(n>=f.bodies.size())return "no drawn other-player body "+std::to_string(n)+" ("+std::to_string(f.bodies.size())+" drawn)";
        out=f.bodies[n];out[2]+=ChestM;return {};};
    auto placeOf=[&](Vec3& out)->std::string{
        if(c.place){out=*c.place;return {};}
        return bodyAt(c.body.value_or(0),out);};
    if(world_&&f.world!=world_)return drop(f,"the world changed");
    switch(c.verb){
    case Verb::Gates:case Verb::Row:return {};
    case Verb::Project:{
        if(!n_.project)return refuse(verb,"the projection call is not bound");
        if(const std::string why=checkProject(*f.s,f.base);!why.empty())return refuse(verb,"function check failed: "+why);
        uint64_t at=0;uint32_t idx=0;std::string why;
        if(!findRecord(*f.s,f.base,c.id,at,idx,why))return refuse(verb,why);
        double p[3]{};if(!f.s->read(at+RecPlace,p,sizeof p)||!std::isfinite(p[0])||!std::isfinite(p[1])||!std::isfinite(p[2]))return refuse(verb,"the record's place is not readable");
        const Vec3 pt{p[0],p[1],p[2]+ProjectRaiseM};float mx=-1.0f;
        const bool ok=n_.project(pt,ProjectLimit,&mx);
        return {"PROMPT project id="+std::to_string(c.id)+" point="+at3(pt)+" (record raised "+num(ProjectRaiseM)+" m) limit="+num(ProjectLimit)+" result="+(ok?"true":"false")+" max="+num(double(mx))+
            (ok?"":" (false: the camera is missing or the point is outside the view or beyond the limit)")};}
    case Verb::Dump:{std::vector<uint32_t> mine;for(const auto& [id,r]:recs_){(void)r;mine.push_back(id);}return dumpLines(*f.s,f.base,f.porter,mine);}
    case Verb::Reg:{
#ifndef MUTANT_PROMPTLAB_MAX
        if(recs_.size()>=MaxMine)return refuse(verb,"more than "+std::to_string(MaxMine)+" records of the mod's own");
#endif
        if(recs_.count(c.id))return refuse(verb,"id "+std::to_string(c.id)+" is already registered by this tool (use at, or clear it first)");
        if(listed(f,c.id))return refuse(verb,"id "+std::to_string(c.id)+" is already in the game's list (the game ignores a second register)");
        Rec r;r.slot=c.slot;r.label=c.label;r.arg5=c.arg5;r.flag=c.flag;r.angleDeg=c.angleDeg;
        if(const std::string why=placeOf(r.place);!why.empty())return refuse(verb,why);
        if(const std::string why=put(f,c.id,r);!why.empty()){if(listed(f,c.id))n_.unregisterInfo(c.id);return refuse(verb,why+" (the record was unregistered)");}
        if(!listed(f,c.id))return refuse(verb,"the call returned but the id is not in the game's list");
        if(recs_.empty())world_=f.world;
        const std::string line="PROMPT reg ok id="+std::to_string(c.id)+" slot="+std::to_string(r.slot)+" label="+std::to_string(r.label)+" arg5="+std::to_string(r.arg5)+" flag="+std::to_string(r.flag)+
            " at "+at3(r.place)+" limit="+num(r.angleDeg)+"deg block="+hex(reinterpret_cast<uintptr_t>(r.block.get()))+" mine="+std::to_string(recs_.size()+1);
        recs_.emplace(c.id,std::move(r));return {line};}
    case Verb::At:{
        auto it=recs_.find(c.id);if(it==recs_.end())return refuse(verb,"id "+std::to_string(c.id)+" is not one this tool made");
        Vec3 p{};if(const std::string why=placeOf(p);!why.empty())return refuse(verb,why);
        n_.unregisterInfo(c.id);it->second.place=p;
        if(const std::string why=put(f,c.id,it->second);!why.empty()){if(listed(f,c.id))n_.unregisterInfo(c.id);recs_.erase(it);return refuse(verb,why+" (record unregistered and forgotten)");}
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
    for(auto it=recs_.begin();it!=recs_.end();){
        const uint32_t id=it->first;Rec& r=it->second;
        if(!r.follow){++it;continue;}
        if(*r.follow>=f.bodies.size()){if(!r.lost){r.lost=true;out.push_back("PROMPT follow id="+std::to_string(id)+": body "+std::to_string(*r.follow)+" is not drawn, the record stays");}++it;continue;}
        r.lost=false;Vec3 p=f.bodies[*r.follow];p[2]+=ChestM;
        const double d=std::sqrt((p[0]-r.place[0])*(p[0]-r.place[0])+(p[1]-r.place[1])*(p[1]-r.place[1])+(p[2]-r.place[2])*(p[2]-r.place[2]));
        if(d<MoveEpsM){++it;continue;}
        if(!checked){checked=true;if(f.s&&!check(*f.s,f.base).empty()){auto l=drop(f,"the function check failed");out.insert(out.end(),l.begin(),l.end());return out;}}
        n_.unregisterInfo(id);r.place=p;
        if(const std::string why=put(f,id,r);!why.empty()){
            if(listed(f,id))n_.unregisterInfo(id);
            out.push_back("PROMPT follow id="+std::to_string(id)+": "+why+" (record unregistered and forgotten)");it=recs_.erase(it);continue;}
        ++it;}
    if(recs_.empty())world_=0;
    return out;}

// ---- the direct HUD row ----
Header makeHeader(uint32_t token,uint32_t action,uint32_t label,uint8_t source,uint32_t function){
    Header h{};
    // 0x302b940: token and action zero, label zero, both descriptors {source 7, function -1, style 0}.
    for(size_t d:{size_t(RowDesc1),size_t(RowDesc2)}){h[d]=SourceNone;const uint32_t none=FunctionNone;std::memcpy(h.data()+d+4,&none,4);}
    std::memcpy(h.data()+RowToken,&token,4);std::memcpy(h.data()+RowAction,&action,4);std::memcpy(h.data()+RowLabelAt,&label,4);
    h[RowDesc1]=source;std::memcpy(h.data()+RowDesc1+4,&function,4);
    return h;}
int pickRow(const uint8_t active[RowCount],const uint32_t token[RowCount]){
#ifndef MUTANT_PROMPTLAB_ROW_OWN
    for(int i=0;i<RowCount;++i)if(active[i]&&token[i]==ModToken)return i;
#endif
    for(int i=0;i<RowCount;++i)if(!active[i])return i;
#ifndef MUTANT_PROMPTLAB_ROW_FULL
    return -1;
#else
    return RowCount;
#endif
}
RowSelection rowSelect(const RowRequest& rq,const RowPicture& pic){
    RowSelection r;
    if(!rq.gated){r.ok=true;return r;}
    if(!pic.porterOk){r.why="the porter's place is not readable";return r;}
    if(rq.body>=pic.bodies||rq.body>=MaxRowBodies){r.why="the chosen body is not drawn";return r;}
    const Vec3& b=pic.at[rq.body];
    const double dx=b[0]-pic.pos[0],dy=b[1]-pic.pos[1];
#ifndef MUTANT_PROMPTLAB_ROW_PLANAR
    r.dist=std::sqrt(dx*dx+dy*dy);
#else
    const double dz=b[2]-pic.pos[2];r.dist=std::sqrt(dx*dx+dy*dy+dz*dz);
#endif
#ifndef MUTANT_PROMPTLAB_ROW_RANGE_TEST
    if(r.dist>rq.range){r.why="the porter is outside the range of the body";return r;}
#endif
    const float ang=r.dist<1e-6?0.0f:selectorAngle(pic.pos[0],pic.pos[1],pic.fwd[0],pic.fwd[1],b[0],b[1]);
    r.angleDeg=double(ang)*180.0/Pi;
#ifndef MUTANT_PROMPTLAB_ROW_FACING
    if(ang>float(RowConeDeg*Pi/180.0)){r.why="the porter is not facing the body";return r;}
#endif
    r.ok=true;return r;}

void RowShow::step(const discovery::Sampler& s,uint64_t base,uint64_t P,const RowRequest& rq,const RowPicture& pic,const RowNative& n,RowBoard& out){
    uint64_t A=0;
    {const auto U=ptrAt(s,base+HudGlobal);const auto a=U?ptrAt(s,*U+HudActionSource):std::nullopt;if(a)A=*a;}
    auto emit=[&](RowEvent::Kind k,const char* why,int row){RowEvent e;e.kind=k;e.why=why;e.row=row;e.label=rq.label;e.function=rq.function;out.push(e);};
    auto removeOwned=[&](int keep0=-1,int keep1=-1){
        if(!A)return;
        for(int i=0;i<RowCount;++i){if(i==keep0||i==keep1)continue;
            const uint64_t r=A+RowsAt+RowStride*uint64_t(i);
            const auto tok=rd<uint32_t>(s,r+RowToken);const auto act=rd<uint8_t>(s,r+RowActive);
            if(tok&&act&&*act&&(*tok==ModToken||*tok==DetailsToken)){
#ifndef MUTANT_PROMPTLAB_ROWS_OFF
                n.remove(A,i);
#else
                if(*tok==ModToken)n.remove(A,i);
#endif
            }
        }
    };
    // Hides the row (removing it only while its token is still in it) and says why, once per change.
    auto hide=[&](const char* why){
        if(showing_){
            removeOwned();
#ifdef MUTANT_PROMPTLAB_ROW_TOKEN
            if(A&&index_>=0&&index_<RowCount)n.remove(A,index_);
#endif
            emit(RowEvent::Stopped,why,index_);showing_=false;index_=-1;refused_=why;return;}
        if(rq.on&&(!refused_||std::strcmp(refused_,why)))emit(RowEvent::Refused,why,-1);
        refused_=why;};
    if(!rq.on){if(showing_)hide("asked off");refused_=nullptr;return;}
    if(!pic.play||!pic.world)return hide("the game is not in play");
    if(!P)return hide("no pad operator");
    const auto D=ptrAt(s,P+PadInput);if(!D)return hide("the pad operator's input block is not readable");
    const auto played=rd<uint8_t>(s,*D+PlayByte);
    if(!played||!*played)return hide("the producer is not drawing rows (not in play)");
    if(!A)return hide("the HUD action source is not reachable");
    const auto special=rd<int32_t>(s,A+ActSpecialMode);
    if(!special)return hide("the HUD source mode is not readable");
#ifndef MUTANT_PROMPTLAB_ROW_SPECIAL
    if(*special!=0)return hide("the HUD is in special mode (A+0x220 is not 0)");
#endif
    // The input source as the producer reads it: *(*(P+0x1158)+0x3d10)+5, a null device meaning "none" (7).
    const auto dev=rd<uint64_t>(s,*D+InputDevice);
#ifndef MUTANT_PROMPTLAB_ROW_DEVICE
    if(!dev||!*dev)return hide("the input device is null");
#endif
    const auto src=dev&&*dev?rd<uint8_t>(s,*dev+InputSourceAt):std::optional<uint8_t>(SourceNone);
    if(!src)return hide("the input device is not readable");
#ifndef MUTANT_PROMPTLAB_ROW_SOURCE
    if(*src==SourceNone)return hide("the input source is 7 (none)");
#endif
    // The internal action of the label: the first index of the label in the pad operator's table (0x27a2030's own scan).
    if(!actionOk_||actionP_!=P||actionGen_!=rq.gen||actionFor_!=rq.label){
        actionOk_=false;actionP_=P;actionGen_=rq.gen;actionFor_=rq.label;
        for(size_t k=0;k<PadTableLen;++k){const auto v=rd<uint32_t>(s,P+PadTable+4*k);if(!v)break;if(*v==rq.label){action_=uint32_t(k);actionOk_=true;break;}}}
    if(!actionOk_)return hide("the label is not in the game's label table");
    uint32_t detailAction=0;bool detailOk=!rq.details;
    if(rq.details)for(size_t k=0;k<PadTableLen;++k){const auto v=rd<uint32_t>(s,P+PadTable+4*k);if(!v)break;if(*v==rq.detail.label){detailAction=uint32_t(k);detailOk=true;break;}}
    if(!detailOk)return hide("the details label is not in the game's label table");
    if(rq.gated){const RowSelection sel=rowSelect(rq,pic);if(!sel.ok)return hide(sel.why);}
    uint8_t active[RowCount]{};uint32_t token[RowCount]{};
    for(int i=0;i<RowCount;++i){
        const uint64_t r=A+RowsAt+RowStride*uint64_t(i);
        const auto a=rd<uint8_t>(s,r+RowActive);const auto t=rd<uint32_t>(s,r+RowToken);
        if(!a||!t)return hide("a HUD row is not readable");
        active[i]=*a;token[i]=*t;}
    int i=pickRow(active,token),j=-1;
    if(rq.details){
        i=-1;
        for(int k=0;k<RowCount;++k)if(!active[k]||token[k]==ModToken||token[k]==DetailsToken){
            if(i<0)i=k;else{j=k;break;}}
#ifndef MUTANT_PROMPTLAB_ROWS_CAPACITY
        if(j<0)return hide("two free HUD rows are needed");
#else
        if(j<0)j=i;
#endif
#ifdef MUTANT_PROMPTLAB_ROWS_ORDER
        std::swap(i,j);
#endif
    }
    if(i<0||i>=RowCount)return hide("all eight HUD rows are in use");
    removeOwned(i,j);
    const Header h=makeHeader(ModToken,action_,rq.label,*src,rq.function);
    n.add(A,i,h);n.available(A,i,0);n.executed(A,i,0);n.feedback(A,i,0);n.progress(A,i,0.0f);
    const uint64_t r=A+RowsAt+RowStride*uint64_t(i);
    const auto a=rd<uint8_t>(s,r+RowActive);const auto t=rd<uint32_t>(s,r+RowToken);
    if(!a||!t||!*a||*t!=ModToken)return hide("the game's adder did not take the row");
    if(rq.details){
#ifndef MUTANT_PROMPTLAB_ROWS_DISTINCT
        const uint32_t detailToken=DetailsToken;
#else
        const uint32_t detailToken=ModToken;
#endif
        const Header dh=makeHeader(detailToken,detailAction,rq.detail.label,*src,rq.detail.function);
        n.add(A,j,dh);n.available(A,j,0);n.executed(A,j,0);n.feedback(A,j,0);n.progress(A,j,0.0f);
        const auto da=rd<uint8_t>(s,A+RowsAt+RowStride*uint64_t(j)+RowActive);
        const auto dt=rd<uint32_t>(s,A+RowsAt+RowStride*uint64_t(j)+RowToken);
        if(!da||!dt||!*da||*dt!=DetailsToken){removeOwned();return hide("the game's adder did not take the details row");}
    }
    if(!showing_)emit(RowEvent::Showing,"",i);
    showing_=true;index_=i;refused_=nullptr;}

namespace {
bool bytesAre(const discovery::Sampler& s,uint64_t rva,const uint8_t* want,size_t n,uint8_t* got=nullptr){
    uint8_t buf[32]{};if(n>sizeof buf||!s.read(s.base+rva,buf,n))return false;
    if(got)std::memcpy(got,buf,n);
    return !std::memcmp(buf,want,n);}
}
std::string checkRowSite(const discovery::Sampler& s,uint64_t base){
    (void)base;
    uint8_t got[12]{};
    if(!s.read(s.base+RowSite-7,got,12))return "the producer's call site is not readable";
#ifndef MUTANT_PROMPTLAB_ROW_SITE
    if(std::memcmp(got,RowSiteBytes,12)){
        // Already the mod's own call (the stub's displacement): fine for a second install, not for any other change.
        return "the producer's call site differs from build 13300582 (not the original call)";}
    int32_t rel=0;std::memcpy(&rel,got+8,4);
    if(uint64_t(int64_t(RowSite+5)+rel)!=RowProducer)return "the producer's call does not target 0x27d1460";
#endif
    uint8_t pad[12]{};
    if(!s.read(s.base+RowStub,pad,12))return "the stub padding is not readable";
    for(uint8_t b:pad)if(b!=0xcc)return "the stub padding is in use";
    if(!bytesAre(s,RowProducer,RowProducerBytes,sizeof RowProducerBytes))return "the producer's first bytes differ from build 13300582";
    if(!bytesAre(s,RowAdd,RowAddBytes,sizeof RowAddBytes))return "the row adder's bytes differ from build 13300582";
    if(!bytesAre(s,RowAvail,RowAvailBytes,sizeof RowAvailBytes)||!bytesAre(s,RowExec,RowExecBytes,sizeof RowExecBytes)||!bytesAre(s,RowFeedback,RowFeedbackBytes,sizeof RowFeedbackBytes))
        return "a row state setter's bytes differ from build 13300582";
    if(!bytesAre(s,RowProgress,RowProgressBytes,sizeof RowProgressBytes))return "the row progress setter's bytes differ from build 13300582";
    if(!bytesAre(s,RowRemove,RowRemoveBytes,sizeof RowRemoveBytes))return "the row remover's bytes differ from build 13300582";
    return {};}

const std::array<RowPin,10> RenderPins={{
    {RowUpdate,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0xc5}},
    {StringCtor,{0x40,0x53,0x48,0x83,0xec,0x20,0x45,0x33,0xc0,0x48,0x8b,0xd9,0x4c,0x89,0x01,0x66}},
    {StringRelease,{0x48,0x8b,0x09,0xb8,0xff,0xff,0xff,0xff,0xf0,0x0f,0xc1,0x01,0x83,0xf8,0x01,0x0f}},
    {TextSet,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48}},
    {KeyLookup,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83}},
    {ImageSet,{0x48,0x85,0xd2,0x75,0x0b,0x48,0x8b,0x41,0x28,0x48,0x8b,0x90,0xb8,0x00,0x00,0x00}},
    {KeyEntryCtor,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,0x41}},
    {KeyEntryUpdate,{0x48,0x85,0xd2,0x0f,0x84,0x7c,0x00,0x00,0x00,0x55,0x48,0x83,0xec,0x20,0x48,0x89}},
    {KeyPairRelease,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0xc7,0x41,0x08,0x00,0x00,0x00}},
    {FadeSet,{0xc5,0xe0,0x57,0xdb,0xc5,0xf8,0x2f,0xd3,0x76,0x3a,0xc5,0xfa,0x10,0x89,0xa8,0x00}}
}};
std::string checkRowRenderer(const discovery::Sampler& s,uint64_t base){
#ifndef MUTANT_PROMPTLAB_RENDER_PIN
    for(const auto& p:RenderPins){std::array<uint8_t,16> b{};
        if(!s.read(base+p.rva,b.data(),b.size())||b!=p.bytes)return "renderer target "+hex(p.rva)+" differs from build 13300582";}
    const auto slot=rd<uint64_t>(s,base+RowUpdateSlot);
    if(!slot||*slot!=base+RowUpdate)return "the action renderer update slot differs from build 13300582";
#else
    (void)s;(void)base;
#endif
    return {};}
namespace {
bool elementType(const discovery::Sampler& s,uint64_t e,uint64_t base,uint64_t vt){
    const auto v=rd<uint64_t>(s,e);
#ifndef MUTANT_PROMPTLAB_RENDER_TYPE
    return pointerLike(e)&&v&&*v==base+vt;
#else
    (void)base;(void)vt;return pointerLike(e)&&v;
#endif
}
bool uiString(const discovery::Sampler& s,uint64_t at){
    const auto h=ptrAt(s,at);const auto n=h?rd<int32_t>(s,*h+8):std::nullopt;
#ifndef MUTANT_PROMPTLAB_RENDER_STRING
    return n&&*n>=0&&*n<=4096;
#else
    return n.has_value();
#endif
}
std::string textHex(const discovery::Sampler& s,uint64_t e){
    const auto h=ptrAt(s,e+TextString);const auto n=h?rd<int32_t>(s,*h+8):std::nullopt;
    if(!n||*n<0||*n>4096)return "unknown";
    std::string out;
    for(int i=0;i<std::min(*n,int(MaxRowText));++i){const auto u=rd<uint16_t>(s,*h+0x10+2*uint64_t(i));if(!u)return "unknown";
        char b[5];std::snprintf(b,sizeof b,"%04x",*u);out+=b;}
    return out+(*n>int(MaxRowText)?" (truncated)":"");}
bool renderSource(const discovery::Sampler& s,uint64_t base,uint64_t logic,uint64_t& A){
    if(!elementType(s,logic,base,RowLogicVtable))return false;
    const auto U=ptrAt(s,base+HudGlobal);const auto current=U?ptrAt(s,*U+HudActionSource):std::nullopt;
    const auto source=ptrAt(s,logic+RenderSource);
    if(!current||!source)return false;
#ifndef MUTANT_PROMPTLAB_RENDER_SOURCE
    if(*current!=*source)return false;
#endif
    const auto special=rd<int32_t>(s,*source+ActSpecialMode);const auto mode=rd<int32_t>(s,logic+0xc0);
    if(!special||!mode)return false;
#ifndef MUTANT_PROMPTLAB_RENDER_MODE
    if(*special||*mode)return false;
#endif
    A=*source;return true;}
bool keyboardTable(const discovery::Sampler& s,uint64_t manager,uint64_t& table,uint32_t& cap){
    const auto t=ptrAt(s,manager+0x20);const auto c=rd<uint32_t>(s,manager+0x2c);
#ifndef MUTANT_PROMPTLAB_RENDER_TABLE
    if(!t||!c||!*c||*c>4096||(*c&(*c-1)))return false;
#endif
    table=t.value_or(0);cap=c.value_or(0);return true;
}
}
std::array<uint32_t,4> keyboardBinding(uint32_t key){
#ifndef MUTANT_PROMPTLAB_KEY_TAG
    return {2,0,0,key}; // EKeyCode: tag 1 is EMouseButton, despite both using integer constants.
#else
    return {1,0,0,key};
#endif
}
void ExtraKeycap::report(const std::string& status){
    if(status==last_)return;
    last_=status;lines_.push_back("PROMPT row H keycap "+status);
}
void ExtraKeycap::reset(const KeycapNative& n){
    if(constructed_){
        const auto normal=entry_[2],hold=entry_[4];
#ifndef MUTANT_PROMPTLAB_KEY_RELEASE
        n.release(entry_.data()+4);n.release(entry_.data()+2);
#endif
        report("released: normal-handle="+hex(normal)+" hold-handle="+hex(hold));
    }
    entry_={};constructed_=attempted_=loaded_=applied_=false;epoch_={};last_.clear();
}
void ExtraKeycap::sync(const discovery::Sampler& s,uint64_t base,uint64_t world,const KeycapNative& n){
    const auto U=ptrAt(s,base+HudGlobal);
    const auto service=U?ptrAt(s,*U+0x3c0):std::nullopt;
    const auto collection=U?ptrAt(s,*U+0x388):std::nullopt;
    const auto help=collection?ptrAt(s,*collection+0x328):std::nullopt;
    const std::array<uint64_t,4> epoch={world,U.value_or(0),service.value_or(0),help.value_or(0)};
#ifndef MUTANT_PROMPTLAB_KEY_EPOCH
    if(epoch!=epoch_)reset(n);
#endif
    epoch_=epoch;
}
uint64_t ExtraKeycap::step(const discovery::Sampler& s,uint64_t base,uint64_t world,const KeycapNative& n){
    sync(s,base,world,n);
    const uint64_t help=epoch_[3];
    auto refuse=[&](const char* why){report(std::string("refused: ")+why);return uint64_t(0);};
    if(!world||!epoch_[1]||!epoch_[2]||!help)return refuse("HUD streaming/resource not ready");
    if(!n.construct||!n.update||!n.release)return refuse("native streaming helpers unavailable");
    if(!elementType(s,help,base,KeyHelpVtable))return refuse("key-help resource type differs");
    const auto count=rd<uint32_t>(s,help+0x30);const auto array=ptrAt(s,help+0x38);
#ifndef MUTANT_PROMPTLAB_KEY_RESOURCE_BOUND
    if(!count||!*count||*count>512||!array)return refuse("keyboard resource list not ready or out of bounds");
#endif
    uint64_t icon=0;
    for(uint32_t i=0;i<count.value_or(0);++i){
        const auto resource=ptrAt(s,array.value_or(0)+8*uint64_t(i));
        if(!resource||!elementType(s,*resource,base,KeyCodeVtable))return refuse("keyboard resource entry type differs");
        const auto key=rd<uint32_t>(s,*resource+0x20);
        if(!key)return refuse("keyboard resource key unreadable");
#ifndef MUTANT_PROMPTLAB_KEY_MATCH
        if(*key!=0x6b)continue;
#endif
#ifndef MUTANT_PROMPTLAB_KEY_DUPLICATE
        if(icon)return refuse("duplicate H resource");
#endif
        const auto input=ptrAt(s,*resource+0x28);
        if(!input||!elementType(s,*input,base,InputIconVtable))return refuse("H input-icon resource type differs");
        icon=*input;
    }
    if(!icon)return refuse("H absent from keyboard resource list");
    // 0x1de1350 dereferences the cptr's indirection, then tests its object's UUID at +0x10/+0x18.
    // Validate both references before the updater can call it; a missing hold UUID is allowed.
#ifndef MUTANT_PROMPTLAB_KEY_REFERENCE
    for(uint64_t offset:{uint64_t(0x20),uint64_t(0x28)}){
        const auto ref=ptrAt(s,icon+offset);const auto object=ref?rd<uint64_t>(s,*ref):std::nullopt;
        if(!object)return refuse("H texture reference unreadable");
        if(!*object){if(offset==0x20)return refuse("H normal texture reference empty");continue;}
        if(!pointerLike(*object))return refuse("H texture reference invalid");
        const auto lo=rd<uint64_t>(s,*object+0x10),hi=rd<uint64_t>(s,*object+0x18);
        if(!lo||!hi)return refuse("H texture UUID unreadable");
        if(offset==0x20&&!*lo&&!*hi)return refuse("H normal texture UUID empty");
    }
#endif
#ifndef MUTANT_PROMPTLAB_KEY_ONCE
    if(!attempted_){
#else
    {
#endif
        attempted_=true;constructed_=true; // partial construction is still destructible (null pairs are accepted)
        n.construct(entry_,keyboardBinding(0x6b));
        report("requested: EKeyCode 0x6b resource="+hex(icon)+" normal-handle="+hex(entry_[2])+" hold-handle="+hex(entry_[4]));
    }
#ifndef MUTANT_PROMPTLAB_KEY_ALLOC
    if(!pointerLike(entry_[2])||!pointerLike(entry_[4]))return refuse("stream handle allocation failed");
#endif
    n.update(entry_,icon); // same object refs each frame: polls, does not allocate a new entry
    const auto flags=rd<uint8_t>(s,entry_[2]+0x40);
#ifndef MUTANT_PROMPTLAB_KEY_PENDING
    if(!flags||(*flags&6))return 0; // dirty/loading; the updater can return the game's placeholder texture
#endif
    if(!pointerLike(entry_[3]))return 0;
    if(!loaded_){report("loaded: normal texture="+hex(entry_[3]));loaded_=true;}
    return entry_[3];
}
std::vector<std::string> KeycapReport::step(const discovery::Sampler& s,uint64_t base){
    if(logged_)return {};
    const auto U=ptrAt(s,base+HudGlobal);const auto manager=U?ptrAt(s,*U+0x3c8):std::nullopt;
    uint64_t table=0;uint32_t cap=0;if(!manager||!keyboardTable(s,*manager,table,cap))return {};
    std::vector<uint32_t> keys;
    for(uint32_t i=0;i<cap;++i){
        const uint64_t slot=table+0x18*uint64_t(i);const auto hash=rd<uint32_t>(s,slot);
        if(!hash)return {};
        if(!*hash)continue;
        const auto key=rd<uint32_t>(s,slot+8);const auto entry=ptrAt(s,slot+0x10);
        if(!key||!entry)return {};
        const auto texture=rd<uint64_t>(s,*entry+0x18);if(!texture)return {};
#ifndef MUTANT_PROMPTLAB_KEY_REPORT_READY
        const auto handle=ptrAt(s,*entry+0x10);const auto flags=handle?rd<uint8_t>(s,*handle+0x40):std::nullopt;
        if(!flags||(*flags&6))continue;
#endif
        if(pointerLike(*texture))keys.push_back(*key);
    }
    std::sort(keys.begin(),keys.end());keys.erase(std::unique(keys.begin(),keys.end()),keys.end());
    std::string line="PROMPT row keyboard keycaps loaded (EKeyCode):";
    for(uint32_t key:keys){line+=" "+hex(key);if(key>=0x64&&key<=0x7d)line+="("+std::string(1,char('A'+key-0x64))+")";}
    if(keys.empty())line+=" none";
#ifndef MUTANT_PROMPTLAB_KEY_REPORT_ONCE
    logged_=true;
#endif
    return {line};
}
std::string renderRow(const discovery::Sampler& s,uint64_t base,uint64_t logic,const RowRequest& rq,const RowPicture& pic,const RowRenderNative& n){
    uint64_t A=0;
    std::string refusal;
    if(!pic.play||!pic.world||!renderSource(s,base,logic,A))return "renderer/source not ready";
    for(int i=0;i<RowCount;++i){
        const uint64_t item=logic+RenderStride*uint64_t(i),r=A+RowsAt+RowStride*uint64_t(i);
        const auto token=rd<uint32_t>(s,r+RowToken),cached=rd<uint32_t>(s,item+RenderToken);
        const auto active=rd<uint8_t>(s,item+RenderActive);
#ifndef MUTANT_PROMPTLAB_RENDER_OWN
        if(!token||!cached||(*token!=ModToken&&*token!=DetailsToken)||*cached!=*token||!active||!*active)continue;
#else
        if(!token||!cached||!active||!*active)continue;
#endif
        const bool details=*token==DetailsToken;
#ifdef MUTANT_PROMPTLAB_ROWS_TEXT
        const RowContent& appearance=static_cast<const RowContent&>(rq);
#else
        const RowContent& appearance=details?rq.detail:static_cast<const RowContent&>(rq);
#endif
        const bool on=rq.on&&(!details||rq.details);
        // The source and the renderer must both still identify this row as ours. No retained element pointers.
        const auto text=ptrAt(s,item+RenderText),caution=ptrAt(s,item+RenderCaution);
        if(!text||!caution||!elementType(s,*text,base,TextVtable)||!elementType(s,*caution,base,TextVtable)||
           !uiString(s,*text+TextString)||!uiString(s,*caution+TextString)||!uiString(s,item+RenderString))return "text elements not ready";
        for(uint64_t e:{*text,*caution}){
            if(on&&appearance.text[0]){
#ifndef MUTANT_PROMPTLAB_RENDER_TEXT
                n.text(e,appearance.text);
#endif
            }else{
#ifndef MUTANT_PROMPTLAB_RENDER_RESTORE
                n.nativeText(e,item+RenderString); // label's string, including after `text` with no payload / off
#endif
            }
        }
        if(on&&!appearance.glyphOff&&appearance.vk){
            const auto applyKey=[&]()->std::string{
            const auto key=rowKey(appearance.vk);if(!key)return "unknown Windows VK";
            const auto U=ptrAt(s,base+HudGlobal);const auto manager=U?ptrAt(s,*U+0x3c8):std::nullopt;
            uint64_t table=0;uint32_t cap=0;
            if(!manager||!keyboardTable(s,*manager,table,cap))return "keyboard icon table not ready";
            const auto glyph=ptrAt(s,item+RenderGlyph);
            if(!glyph||!elementType(s,*glyph,base,ImageVtable))return "glyph element not ready";
            uint64_t texture=n.key(*manager,keyboardBinding(*key));
#ifndef MUTANT_PROMPTLAB_KEY_EXTRA
            if(!pointerLike(texture)&&n.extraKey)texture=n.extraKey();
#endif
#ifndef MUTANT_PROMPTLAB_RENDER_LOADED
            if(!pointerLike(texture))return "H normal keycap is not loaded";
#endif
            n.image(*glyph,texture);
            return {};};
            const std::string why=applyKey();if(!why.empty())refusal=why;
        }
    }
    return refusal;}
void RowGlyphs::report(unsigned row,const std::string& status){
    if(last_[row]==status)return;
    last_[row]=status;lines_.push_back("PROMPT row glyph "+std::to_string(row)+" "+status);
}
void RowGlyphs::restore(const discovery::Sampler& s,uint64_t base,const RowRenderNative& n){
    // The item may now be native, inactive or in another source/mode. Undo our opacity before native setup/animation.
    // A destroyed/replaced image must never be dereferenced for a write, even during unload.
    std::vector<Saved> pending;
    for(const auto& old:saved_){
        const auto image=ptrAt(s,old.logic+old.offset);
        std::array<uint8_t,16> uuid{};
#ifndef MUTANT_PROMPTLAB_GLYPH_IDENTITY
        if(!elementType(s,old.logic,base,RowLogicVtable)||!image||*image!=old.image||
           !elementType(s,*image,base,ImageVtable)||rd<uint64_t>(s,*image+0x28)!=old.resource||
           !s.read(*image+8,uuid.data(),uuid.size())||uuid!=old.uuid)continue;
#else
        (void)image;(void)uuid;(void)base;
#endif
        Fade current{};
        if(!s.read(old.image+FadeAt,current.data(),sizeof current))continue;
#ifndef MUTANT_PROMPTLAB_GLYPH_CHANGED
        if(current!=Fade{})continue; // a native writer already replaced our zero opacity/rate
#endif
#ifndef MUTANT_PROMPTLAB_GLYPH_RESTORE
        if(!n.restoreFade||!n.restoreFade(old.image,old.fade))pending.push_back(old);
#else
        (void)n;
#endif
    }
    saved_=std::move(pending);
}
void RowGlyphs::step(const discovery::Sampler& s,uint64_t base,uint64_t logic,const RowRequest& rq,const RowPicture& pic,const RowRenderNative& n){
    uint64_t A=0;
    const bool pending=!saved_.empty();
    for(unsigned row=0;row<2;++row){
        const bool requested=rq.on&&(row==0||rq.details);
        const bool off=requested&&(row==0?rq.glyphOff:rq.detail.glyphOff);
        if(!off){if(requested||!last_[row].empty())report(row,pending?"on refused: previous opacity restore is pending":"on applied: native opacity restored");continue;}
        auto refuse=[&](const char* why){report(row,std::string("off refused: ")+why);};
        if(pending){refuse("previous opacity restore is pending");continue;}
        if(!pic.play||!pic.world||!renderSource(s,base,logic,A)){refuse("renderer/source not ready");continue;}
        bool found=false;
        for(int i=0;i<RowCount;++i){
            const uint64_t item=logic+RenderStride*uint64_t(i),r=A+RowsAt+RowStride*uint64_t(i);
            const uint32_t want=row?DetailsToken:ModToken;
            const auto token=rd<uint32_t>(s,r+RowToken),cached=rd<uint32_t>(s,item+RenderToken);
            const auto active=rd<uint8_t>(s,item+RenderActive),sourceActive=rd<uint8_t>(s,r+RowActive);
#ifndef MUTANT_PROMPTLAB_GLYPH_OWN
            if(!token||*token!=want||!cached||*cached!=want||!active||!*active||!sourceActive||!*sourceActive)continue;
#else
            (void)token;(void)cached;(void)active;(void)sourceActive;(void)want;
#endif
            found=true;
            std::vector<Saved> pair;
            for(uint64_t off:{RenderGlyph,RenderGlyph+0x90}){
                Saved old;old.logic=logic;old.offset=RenderStride*uint64_t(i)+off;
                const auto image=ptrAt(s,item+off);
                if(!image||!elementType(s,*image,base,ImageVtable))break;
                old.image=*image;
                const auto resource=ptrAt(s,*image+0x28);
                if(!resource||!s.read(*image+8,old.uuid.data(),old.uuid.size())||!s.read(*image+FadeAt,old.fade.data(),sizeof old.fade))break;
                old.resource=*resource;
#ifndef MUTANT_PROMPTLAB_GLYPH_FINITE
                if(!std::isfinite(old.fade[0])||old.fade[0]<0||old.fade[0]>1||!std::isfinite(old.fade[1]))break;
#endif
                // Image elements must belong exclusively to this row; do not hide a shared template/native image.
                bool shared=false;
                for(int j=0;j<RowCount;++j)for(uint64_t d:{RenderGlyph,RenderGlyph+0x90}){
                    if(j==i&&d==off)continue;
                    const auto other=rd<uint64_t>(s,logic+RenderStride*uint64_t(j)+d);
                    if(!other||*other==*image)shared=true;
                }
#ifndef MUTANT_PROMPTLAB_GLYPH_SHARED
                if(shared)break;
#else
                (void)shared;
#endif
                pair.push_back(old);
            }
            if(pair.size()!=2||!n.hideGlyph||!n.restoreFade){refuse("two exclusive HUDImage elements with readable opacity are required");break;}
            bool applied=true;
            for(const auto& old:pair){
                // Save before the call, so a partial failure is still reversible.
                saved_.push_back(old);
#ifndef MUTANT_PROMPTLAB_GLYPH_HIDE
                if(!n.hideGlyph(old.image)){applied=false;break;}
#endif
#ifdef MUTANT_PROMPTLAB_GLYPH_SECOND
                break;
#endif
            }
            if(!applied){restore(s,base,n);refuse("opacity setter refused writable memory");}
            else report(row,"off applied: both HUDImage glyphs have zero opacity");
            break;
        }
        if(!found)refuse("matching active source/cached mod row not ready");
    }
}
std::vector<std::string> rowElements(const discovery::Sampler& s,uint64_t base,uint64_t logic){
    uint64_t A=0;if(!renderSource(s,base,logic,A))return {"PROMPT row elements refused: renderer/source not ready"};
    std::vector<std::string> out={"PROMPT row elements logic="+hex(logic)+" A="+hex(A)+" (after native update)"};
    for(int i=0;i<RowCount;++i){
        const uint64_t item=logic+RenderStride*uint64_t(i),r=A+RowsAt+RowStride*uint64_t(i);
        const auto token=rd<uint32_t>(s,r+RowToken),cached=rd<uint32_t>(s,item+RenderToken);
        std::string line="PROMPT row elements row "+std::to_string(i)+" token="+hx(token)+" cached="+hx(cached);
        for(const auto off:{RenderText,RenderCaution,RenderGlyph,RenderGlyph+0x90}){
            const auto e=ptrAt(s,item+off);line+=" +"+hex(off)+"="+(e?hex(*e):"unknown");
            if(off==RenderText||off==RenderCaution)line+=" text="+(e&&elementType(s,*e,base,TextVtable)?textHex(s,*e):"unknown");
            else {const auto fade=e&&elementType(s,*e,base,ImageVtable)?rd<float>(s,*e+FadeAt):std::nullopt;line+=" opacity="+(fade?num(*fade):"unknown");}}
        out.push_back(line);
    }
    return out;}

std::vector<std::string> rowDumpLines(const discovery::Sampler& s,uint64_t base){
    std::vector<std::string> out;
    const auto U=ptrAt(s,base+HudGlobal);const auto A=U?ptrAt(s,*U+HudActionSource):std::nullopt;
    if(!A){out.push_back("PROMPT row dump refused: the HUD action source is not reachable");return out;}
    const auto special=rd<int32_t>(s,*A+ActSpecialMode);
    out.push_back("PROMPT row dump A="+hex(*A)+" special(+0x220)="+(special?std::to_string(*special):std::string("unknown"))+(special&&*special?" (special mode: the row is refused)":""));
    for(int i=0;i<RowCount;++i){
        const uint64_t r=*A+RowsAt+RowStride*uint64_t(i);
        const auto act=rd<uint8_t>(s,r+RowActive);const auto av=rd<uint8_t>(s,r+RowAvailable);const auto tok=rd<uint32_t>(s,r+RowToken);const auto action=rd<uint32_t>(s,r+RowAction);const auto label=rd<uint32_t>(s,r+RowLabelAt);
        std::string line="PROMPT row dump row "+std::to_string(i)+" active="+(act?std::to_string(*act):std::string("unknown"))+" token="+hx(tok)+(tok&&*tok==ModToken?" (mine)":tok&&*tok==DetailsToken?" (mine details)":"")+" action="+un(action)+" label="+un(label);
        for(const uint64_t d:{uint64_t(RowDesc1),uint64_t(RowDesc2)}){
            const auto src=rd<uint8_t>(s,r+d);const auto fn=rd<uint32_t>(s,r+d+4);const auto st=rd<uint32_t>(s,r+d+8);
            line+=std::string(d==RowDesc1?" desc1":" desc2")+" source="+(src?std::to_string(*src):std::string("unknown"))+" function="+hx(fn)+" style="+un(st);}
        line+=" +28="+(act?std::to_string(*act):std::string("unknown"))+" +29="+(av?std::to_string(*av):std::string("unknown"));
        out.push_back(line);}
    return out;}

RowPicture rowPicture(const Frame& f){
    RowPicture p;p.play=f.inWorld&&f.world;p.world=f.world;
    if(f.s&&f.porter){double e[3]{};float fw[3]{};
        if(f.s->read(f.porter+EntPos,e,sizeof e)&&f.s->read(f.porter+EntFwd,fw,sizeof fw)&&std::isfinite(e[0])&&std::isfinite(e[1])&&std::isfinite(e[2])&&std::isfinite(fw[0])&&std::isfinite(fw[1])){
            p.porterOk=true;p.pos={e[0],e[1],e[2]};p.fwd[0]=fw[0];p.fwd[1]=fw[1];}}
    for(const auto& b:f.bodies){if(p.bodies>=MaxRowBodies)break;p.at[p.bodies++]=b;}
    return p;}

std::vector<std::string> RowLab::run(const Command& c,const Frame& f){
    auto refuse=[&](const std::string& why){return std::vector<std::string>{"PROMPT row refused: "+why};};
    if(c.row==RowMode::Dump){
        if(!f.s)return refuse("no game memory reader");
        return rowDumpLines(*f.s,f.base);}
    if(c.row==RowMode::Off){
        RowRequest q;q.gen=++gen_;board_.publish(q);still_.clear();
        return {installed_?"PROMPT row off ok: both mod rows stop next frame (only matching tokens are removed)":"PROMPT row off ok: nothing was shown"};}
    if(c.row==RowMode::Text||c.row==RowMode::Key||c.row==RowMode::Glyph){
        RowRequest q=board_.request();if(!q.on)return refuse("turn a row on first");
        if(c.rowIndex>1)return refuse("row index must be 0 or 1");
        if(c.row!=RowMode::Key&&c.rowIndex==1&&!q.details)return refuse("add the details row first");
        if(c.row==RowMode::Glyph)(c.rowIndex==1?q.detail.glyphOff:q.glyphOff)=c.glyphOff;
        else if(c.row==RowMode::Key){if(!rowKey(c.vk))return refuse("unknown Windows VK (only H / 0x48 is supported)");q.vk=c.vk;}
        else if(c.rowIndex==1)q.detail.text=c.text;
        else q.text=c.text;
        q.gen=++gen_;board_.publish(q);
        if(c.row==RowMode::Glyph)return {"PROMPT row glyph "+std::to_string(c.rowIndex)+(c.glyphOff?" off queued":" on queued: native glyph refresh resumes")};
        return {c.row==RowMode::Text?"PROMPT row text queued (empty restores the label's text)":"PROMPT row key queued: Windows VK 0x48 -> EKeyCode 0x6b (H; keyboard only)"};}
    if(c.row==RowMode::Elements||c.row==RowMode::Keycaps){
        if(!bound_||!h_.install||!f.s)return refuse("the renderer hook is not bound");
        if(!f.inWorld||!f.world)return refuse("not in game");
        if(!installed_){if(const std::string why=h_.install(board_);!why.empty())return refuse("hook not installed: "+why);installed_=true;}
        board_.publish(rowPicture(f));
        if(c.row==RowMode::Keycaps)board_.keycaps();else board_.inspect();
        return {c.row==RowMode::Keycaps?"PROMPT row keycaps queued: waiting for the native renderer callback":"PROMPT row elements queued: waiting for the native renderer callback"};}
    if(const std::string why=validateRow(c.label,c.function);!why.empty())return refuse(why);
    if(c.row==RowMode::Add){
        RowRequest q=board_.request();if(!q.on)return refuse("turn an action row on first");
        if(q.details)return refuse("two mod rows already requested");
        q.details=true;q.detail.label=c.label;q.detail.function=c.function;
#ifndef MUTANT_PROMPTLAB_GLYPH_DEFAULT
        q.detail.glyphOff=true;
#endif
        q.gen=++gen_;board_.publish(q);
        return {"PROMPT row add queued: details row 1 follows action row 0, with the same body/range guards"};}
    if(!bound_||!h_.install)return refuse(h_.unavailable.empty()?"the row hook is not bound":h_.unavailable);
    if(!f.s)return refuse("no game memory reader");
    if(!f.inWorld||!f.world)return refuse("not in game");
    if(c.body&&!c.range)return refuse("a body needs a range");
    if(!installed_){
        if(const std::string why=h_.install(board_);!why.empty())return refuse("hook not installed: "+why);
        installed_=true;}
    RowRequest q;q.on=true;q.label=c.label;q.function=c.function;q.gated=c.body.has_value();q.body=c.body.value_or(0);q.range=c.range;q.gen=++gen_;
    board_.publish(rowPicture(f));board_.publish(q);
    return {"PROMPT row on label="+hex(c.label)+" function="+hex(c.function)+(q.gated?" body "+std::to_string(q.body)+" range "+num(q.range)+" m, facing within "+num(RowConeDeg)+"deg":std::string(" always"))+
        " (the row shows after the game's next action update; `PROMPT row showing` or `refused` follows)"};}
double RowLab::now() const {
    if(clock)return clock();
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
std::vector<std::string> RowLab::frame(const Frame& f){
    std::vector<std::string> out;if(!installed_)return out;
    board_.publish(rowPicture(f));
    out=board_.reports();RowEvent e;const double t=now();
    while(board_.pop(e)){
        const std::string tail=" (label "+hex(e.label)+", function "+hex(e.function)+")";
        if(e.kind==RowEvent::Showing){out.push_back("PROMPT row showing: row "+std::to_string(e.row)+tail);still_.clear();}
        else{
            out.push_back(std::string(e.kind==RowEvent::Stopped?"PROMPT row stopped: ":"PROMPT row refused: ")+e.why+tail);
            if(board_.request().on){still_=e.why;stillSince_=stillLast_=t;}else still_.clear();}}
#ifndef MUTANT_PROMPTLAB_ROW_REMIND
    if(!still_.empty()&&board_.request().on&&t-stillLast_>=RowRemindS){
        out.push_back("PROMPT row still not drawn after "+std::to_string(int(t-stillSince_))+" s: "+still_);stillLast_=t;}
#endif
    return out;}

#ifdef _WIN32
Native native(const discovery::Sampler& s){
    Native n;const uint64_t B=s.base;
    n.registerInfo=[B](const Block* b,uint32_t id,uint32_t slot,uint32_t label,uint32_t a5,bool flag){
        reinterpret_cast<void(*)(const void*,uint32_t,uint32_t,uint32_t,uint32_t,uint8_t)>(B+RegisterRva)(b->data(),id,slot,label,a5,flag?1:0);};
    n.unregisterInfo=[B](uint32_t id){reinterpret_cast<void(*)(uint32_t)>(B+UnregisterRva)(id);};
    n.writeF32=[](uint64_t at,float v){
        MEMORY_BASIC_INFORMATION m{};
        if(!at||(at&3)||!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof m)||m.State!=MEM_COMMIT||!(m.Protect&(PAGE_READWRITE|PAGE_EXECUTE_READWRITE)))return false;
        std::memcpy(reinterpret_cast<void*>(at),&v,4);return true;};
    n.project=[B](const Vec3& pt,float limit,float* max){
        const double p[3]={pt[0],pt[1],pt[2]};
        return reinterpret_cast<bool(*)(const double*,float,float*)>(B+ProjectRva)(p,limit,max);};
    return n;}
namespace {
std::atomic<RowBoard*> hookBoard{nullptr};
const discovery::Sampler* hookSampler=nullptr;uint64_t hookBase=0;
RowShow hookShow;RowNative hookNative;bool hookInstalled=false;
using Producer=void(*)(void*);Producer hookProducer=nullptr;
using Renderer=void(*)(uint64_t,uint64_t);Renderer hookRenderer=nullptr;
RowRenderNative hookRenderNative;std::string renderRefusal;KeycapReport hookKeycaps;
ExtraKeycap hookExtraKey;KeycapNative hookKeyNative;std::mutex hookRenderMutex;
RowGlyphs hookGlyphs;
void renderFunction(uint64_t logic,uint64_t context){
    std::lock_guard<std::mutex> lock(hookRenderMutex);
    hookGlyphs.restore(*hookSampler,hookBase,hookRenderNative);
    hookRenderer(logic,context);
    RowBoard* b=hookBoard.load(std::memory_order_acquire);if(!b)return;
    try{
        const auto rq=b->request();const auto pic=b->picture();
        if(!rq.on||!rq.vk||!pic.play||!pic.world)hookExtraKey.reset(hookKeyNative);
        else hookExtraKey.sync(*hookSampler,hookBase,pic.world,hookKeyNative);
        bool extraApplied=false;
        hookRenderNative.extraKey=[&]{const auto texture=hookExtraKey.step(*hookSampler,hookBase,pic.world,hookKeyNative);extraApplied=pointerLike(texture);return texture;};
        const std::string why=renderRow(*hookSampler,hookBase,logic,rq,pic,hookRenderNative);
        hookGlyphs.step(*hookSampler,hookBase,logic,rq,pic,hookRenderNative);
        hookRenderNative.extraKey={};
        if(extraApplied&&why.empty())hookExtraKey.applied();
        std::vector<std::string> lines=hookExtraKey.reports();
        auto glyphLines=hookGlyphs.reports();lines.insert(lines.end(),glyphLines.begin(),glyphLines.end());
        const bool keycaps=b->keycapping();if(keycaps)hookKeycaps.again();
        if((rq.on||keycaps)&&pic.play&&pic.world){auto report=hookKeycaps.step(*hookSampler,hookBase);
            if(keycaps&&report.empty())report.push_back("PROMPT row keycaps refused: keyboard table not ready");
            lines.insert(lines.end(),report.begin(),report.end());}
        if(rq.on&&why!=renderRefusal)lines.push_back(why.empty()?"PROMPT row appearance applied":"PROMPT row appearance refused: "+why);
        renderRefusal=why;
        if(b->inspecting()){
            auto dump=rowElements(*hookSampler,hookBase,logic);lines.insert(lines.end(),dump.begin(),dump.end());
            lines.push_back("PROMPT row elements thread="+std::to_string(GetCurrentThreadId()));}
        if(!lines.empty())b->report(std::move(lines));
    }catch(...){}}
// What the game's producer callback runs: the producer, then the row.
void rowFunction(void* P){
    hookProducer(P);
    RowBoard* b=hookBoard.load(std::memory_order_acquire);if(!b)return;
    try{
        const RowRequest rq=b->request();
        if(!rq.on&&!hookShow.showing())return;
        hookShow.step(*hookSampler,hookBase,reinterpret_cast<uint64_t>(P),rq,b->picture(),hookNative,*b);
    }catch(...){}}
void writeCode(uint64_t at,const void* bytes,size_t n){
    DWORD old=0,ignored=0;if(!VirtualProtect(reinterpret_cast<void*>(at),n,PAGE_EXECUTE_READWRITE,&old))throw std::runtime_error("HUD code cannot be written");
    if(n==4){uint32_t v=0;std::memcpy(&v,bytes,4);*reinterpret_cast<volatile uint32_t*>(at)=v;}   // one store (inside one cache line)
    else if(n==8){uint64_t v=0;std::memcpy(&v,bytes,8);*reinterpret_cast<volatile uint64_t*>(at)=v;}
    else std::memcpy(reinterpret_cast<void*>(at),bytes,n);
    VirtualProtect(reinterpret_cast<void*>(at),n,old,&ignored);FlushInstructionCache(GetCurrentProcess(),reinterpret_cast<void*>(at),n);}
}
std::vector<std::string> rowShutdown(){
    if(!hookInstalled)return {};
    hookBoard.store(nullptr,std::memory_order_release);
    const uint64_t original=hookBase+RowUpdate;writeCode(hookBase+RowUpdateSlot,&original,8);
    const int32_t rel=int32_t(int64_t(RowProducer)-int64_t(RowSite+5));
    writeCode(hookBase+RowSite+1,&rel,4);                                   // the original call first,
    const uint8_t pad[12]={0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc};writeCode(hookBase+RowStub,pad,12);   // then the padding
    hookInstalled=false;
    std::vector<std::string> lines;
    {std::lock_guard<std::mutex> lock(hookRenderMutex);
        hookGlyphs.restore(*hookSampler,hookBase,hookRenderNative);
        hookGlyphs.step(*hookSampler,hookBase,0,RowRequest{},RowPicture{},hookRenderNative);
        lines=hookGlyphs.reports();hookExtraKey.reset(hookKeyNative);
        auto keyLines=hookExtraKey.reports();lines.insert(lines.end(),keyLines.begin(),keyLines.end());}
    Sleep(20);return lines;}   // a thread inside the hook leaves it before the module goes
RowHook rowHook(const discovery::Sampler& s){
    RowHook h;const uint64_t B=s.base;
    h.install=[&s,B](RowBoard& board)->std::string{
        if(hookInstalled)return {};
        if(const std::string why=checkRowSite(s,B);!why.empty())return why;
        if(const std::string why=checkRowRenderer(s,B);!why.empty())return why;
        hookSampler=&s;hookBase=B;hookProducer=reinterpret_cast<Producer>(B+RowProducer);
        hookKeycaps=KeycapReport{};
        hookGlyphs=RowGlyphs{};
        renderRefusal="not applied";
        hookKeyNative.construct=[B](KeyEntry& entry,const std::array<uint32_t,4>& binding){
            reinterpret_cast<void(*)(void*,const void*)>(B+KeyEntryCtor)(entry.data(),binding.data());};
        hookKeyNative.update=[B](KeyEntry& entry,uint64_t icon){reinterpret_cast<void(*)(void*,uint64_t)>(B+KeyEntryUpdate)(entry.data(),icon);};
        hookKeyNative.release=[B](uint64_t* pair){reinterpret_cast<void(*)(uint64_t*)>(B+KeyPairRelease)(pair);};
        hookRenderer=reinterpret_cast<Renderer>(B+RowUpdate);
        hookRenderNative.text=[B](uint64_t e,const RowText& text){
            uint64_t handle=0;
            reinterpret_cast<void(*)(uint64_t*,const uint16_t*)>(B+StringCtor)(&handle,text.data());
            reinterpret_cast<void(*)(uint64_t,const uint64_t*)>(B+TextSet)(e,&handle);
            reinterpret_cast<void(*)(uint64_t*)>(B+StringRelease)(&handle);};
        hookRenderNative.nativeText=[B](uint64_t e,uint64_t str){reinterpret_cast<void(*)(uint64_t,uint64_t)>(B+TextSet)(e,str);};
        hookRenderNative.key=[&s,B](uint64_t manager,const std::array<uint32_t,4>& descriptor){
            const uint64_t entry=reinterpret_cast<uint64_t(*)(uint64_t,const uint32_t*,uint8_t)>(B+KeyLookup)(manager,descriptor.data(),0);
            return pointerLike(entry)?ptrAt(s,entry+0x18).value_or(0):0;};
        hookRenderNative.image=[B](uint64_t e,uint64_t texture){reinterpret_cast<void(*)(uint64_t,uint64_t)>(B+ImageSet)(e,texture);};
        const auto fadeWritable=[](uint64_t e){
            MEMORY_BASIC_INFORMATION m{};const uint64_t at=e+FadeAt;
            return pointerLike(e)&&!(at&3)&&VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof m)&&m.State==MEM_COMMIT&&
                !(m.Protect&(PAGE_GUARD|PAGE_NOACCESS))&&(m.Protect&(PAGE_READWRITE|PAGE_EXECUTE_READWRITE))&&
                at+sizeof(Fade)<=reinterpret_cast<uint64_t>(m.BaseAddress)+m.RegionSize;};
        hookRenderNative.hideGlyph=[B,fadeWritable](uint64_t e){
            if(!fadeWritable(e))return false;
            reinterpret_cast<void(*)(uint64_t,uint8_t,float)>(B+FadeSet)(e,0,0.0f);return true;};
        hookRenderNative.restoreFade=[fadeWritable](uint64_t e,const Fade& fade){
            if(!fadeWritable(e))return false;
            std::memcpy(reinterpret_cast<void*>(e+FadeAt),fade.data(),sizeof fade);return true;};
        hookNative.add=[B](uint64_t A,int i,const Header& hd){reinterpret_cast<void(*)(void*,int,const void*)>(B+RowAdd)(reinterpret_cast<void*>(A),i,hd.data());};
        hookNative.available=[B](uint64_t A,int i,uint8_t v){reinterpret_cast<void(*)(void*,int,uint8_t)>(B+RowAvail)(reinterpret_cast<void*>(A),i,v);};
        hookNative.executed=[B](uint64_t A,int i,uint8_t v){reinterpret_cast<void(*)(void*,int,uint8_t)>(B+RowExec)(reinterpret_cast<void*>(A),i,v);};
        hookNative.feedback=[B](uint64_t A,int i,uint8_t v){reinterpret_cast<void(*)(void*,int,uint8_t)>(B+RowFeedback)(reinterpret_cast<void*>(A),i,v);};
        hookNative.progress=[B](uint64_t A,int i,float v){reinterpret_cast<void(*)(void*,int,float)>(B+RowProgress)(reinterpret_cast<void*>(A),i,v);};
        hookNative.remove=[B](uint64_t A,int i){reinterpret_cast<void(*)(void*,int)>(B+RowRemove)(reinterpret_cast<void*>(A),i);};
        hookBoard.store(&board,std::memory_order_release);
        try{
            const uint64_t renderer=reinterpret_cast<uint64_t>(&renderFunction);writeCode(B+RowUpdateSlot,&renderer,8);
            uint8_t stub[12]={0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0};void* target=reinterpret_cast<void*>(rowFunction);std::memcpy(stub+2,&target,8);
            writeCode(B+RowStub,stub,12);
            const int32_t rel=int32_t(int64_t(RowStub)-int64_t(RowSite+5));writeCode(B+RowSite+1,&rel,4);
        }catch(const std::exception& e){
            hookBoard.store(nullptr,std::memory_order_release);
            const uint64_t original=B+RowUpdate;writeCode(B+RowUpdateSlot,&original,8);
            return e.what();}
        hookInstalled=true;return {};};
    h.uninstall=[]{rowShutdown();};
    return h;}
#else
Native native(const discovery::Sampler&){throw std::runtime_error("promptlab needs Windows");}
RowHook rowHook(const discovery::Sampler&){throw std::runtime_error("the HUD row needs Windows");}
std::vector<std::string> rowShutdown(){return {};}
#endif
}
