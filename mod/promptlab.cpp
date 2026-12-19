#include "promptlab.h"
#include "codepins.h"
#include "image.h"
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
bool readList(const discovery::Sampler& s,mod::ImageBase base,uint64_t& array,uint32_t& count,std::string& why){
    uint64_t G=0;if(!s.read(base+game::DSPlayerSystem::Slot,&G,8)||!pointerLike(G)){why="the player system is not readable";return false;}
    int32_t n=0;if(!s.read(G+ListCount,&n,4)||!s.read(G+ListArray,&array,8)){why="the player system's list is not readable";return false;}
    if(n<0||uint32_t(n)>MaxList){why="the list count reads as "+std::to_string(n);return false;}
    if(n&&!pointerLike(array)){why="the list array is not a pointer";return false;}
    count=uint32_t(n);return true;}
bool ids(const discovery::Sampler& s,mod::ImageBase base,std::vector<uint32_t>& out,std::string& why){
    uint64_t array=0;uint32_t n=0;if(!readList(s,base,array,n,why))return false;
    out.clear();for(uint32_t i=0;i<n;++i){uint32_t id=0;if(!s.read(array+uint64_t(i)*RecordSize,&id,4)){why="a record is not readable";return false;}out.push_back(id);}
    return true;}
// The index and address of the record with this id in the game's list.
bool findRecord(const discovery::Sampler& s,mod::ImageBase base,uint32_t id,uint64_t& at,uint32_t& index,std::string& why){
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

std::string checkProject(const discovery::Sampler& s,mod::ImageBase base){
#ifndef MUTANT_PROMPTLAB_PROJECT_PIN
    (void)base;   // the sampler's own image (codepins.h): a mapped build's moved displacements are the same code
    if(auto why=codepins::differs(s,"projection gate",ProjectRva,ProjectBytes,sizeof ProjectBytes);!why.empty())
        return why.find("not readable")!=std::string::npos?"the projection gate is not readable":"the projection gate's bytes differ from build 13300582";
#else
    (void)s;(void)base;
#endif
    return {};}

const codepins::Pin& unregisterPin(){
    static const codepins::Pin pin{"unregister export",UnregisterRva,{0xe9,0xdb,0x37,0x00,0x00},
        {{"xbox",{0x8b,0xd1,0x48,0x8b,0x0d,-1,-1,-1,-1,0xe9,-1,-1,-1,-1}}}};
    return pin;}

std::string check(const discovery::Sampler& s,mod::ImageBase base){
#ifndef MUTANT_PROMPTLAB_PINS
    if(auto why=codepins::differs(s,"register export",RegisterRva,RegisterBytes,sizeof RegisterBytes);!why.empty())
        return why.find("not readable")!=std::string::npos?"the register export is not readable":"the register export's bytes differ from build 13300582";
    // Xbox: the export loads the player system into rcx itself (the id stays in edx) and jumps to the body.
    if(auto why=codepins::differs(s,unregisterPin());!why.empty())
        return why.find("not readable")!=std::string::npos?"the unregister export is not readable":"the unregister export's bytes differ from build 13300582";
#endif
    uint64_t G=0;if(!s.read(base+game::DSPlayerSystem::Slot,&G,8)||!pointerLike(G))return "the player system is not there yet";
    return {};
}

std::optional<uint64_t> actionObject(const discovery::Sampler& s,mod::ImageBase base,uint64_t porter,std::string& why){
    if(!porter){why="no porter entity";return std::nullopt;}
    uint64_t C=0,P=0,A=0,vt=0;
    if(!s.read(porter+PorterController,&C,8)||!pointerLike(C)){why="the porter's controller is not readable";return std::nullopt;}
    if(!s.read(C,&vt,8)||vt!=base+game::DSPlayerController::Vtable){why="the controller's vtable is not the player controller's";return std::nullopt;}
    if(!s.read(C+ControllerState,&P,8)||!pointerLike(P)){why="the player state is not readable";return std::nullopt;}
    if(!s.read(P,&vt,8)||vt!=base+game::DSPlayerState::Vtable){why="the player state's vtable is not DSPlayerState's";return std::nullopt;}
    if(!s.read(P+StateAction,&A,8)||!pointerLike(A)){why="the player-action object is not readable";return std::nullopt;}
    if(!s.read(A,&vt,8)||vt!=actionVtable(base)){why="the player-action object's vtable is not the build's";return std::nullopt;}
    return A;}

std::vector<std::string> dumpLines(const discovery::Sampler& s,mod::ImageBase base,uint64_t porter,const std::vector<uint32_t>& mine){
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
std::vector<std::string> gatesLines(const discovery::Sampler& s,mod::ImageBase base,uint64_t porter,const std::vector<uint32_t>& mine){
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
    uint64_t G=0;const bool haveG=s.read(base+game::DSPlayerSystem::Slot,&G,8)&&pointerLike(G);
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
    Native n;const mod::ImageBase B=s.base;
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
#else
Native native(const discovery::Sampler&){throw std::runtime_error("promptlab needs Windows");}
#endif
}
