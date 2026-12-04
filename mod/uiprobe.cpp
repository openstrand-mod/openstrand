#include "uiprobe.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#include "notice.h"
#endif
namespace mod::uiprobe {
namespace {
std::string hex(uint64_t v){char b[24];std::snprintf(b,sizeof b,"0x%llx",static_cast<unsigned long long>(v));return b;}
std::string num(double v){char b[40];std::snprintf(b,sizeof b,"%.2f",v);return b;}
bool pointerLike(uint64_t v){return v>=0x10000&&v<0x800000000000ULL;}
template<class T> std::optional<T> rd(const discovery::Sampler& s,uint64_t a){T v{};if(!a||!s.read(a,&v,sizeof v))return std::nullopt;return v;}
std::optional<uint64_t> ptrAt(const discovery::Sampler& s,uint64_t a){const auto v=rd<uint64_t>(s,a);if(!v||!pointerLike(*v))return std::nullopt;return v;}
std::optional<uint64_t> number(const std::string& t){
    if(t.size()>2&&t[0]=='0'&&(t[1]=='x'||t[1]=='X')){
        if(t.size()>18||t.find_first_not_of("0123456789abcdefABCDEF",2)!=std::string::npos)return std::nullopt;
        return uint64_t(std::stoull(t.substr(2),nullptr,16));}
    if(t.empty()||t.size()>19||t.find_first_not_of("0123456789")!=std::string::npos)return std::nullopt;
    return uint64_t(std::stoull(t));}
std::optional<double> seconds(const std::string& t){
    if(t.empty()||t.size()>12||t.find_first_not_of(".0123456789")!=std::string::npos)return std::nullopt;
    char* end=nullptr;const double v=std::strtod(t.c_str(),&end);
    if(!end||*end||!std::isfinite(v)||v<=0||v>MaxSeconds)return std::nullopt;
    return v;}
struct Word {size_t at;std::string text;};
std::vector<Word> words(const std::string& line){
    std::vector<Word> w;size_t i=0;
    while(i<line.size()){
        while(i<line.size()&&(line[i]==' '||line[i]=='\t'||line[i]=='\r'||line[i]=='\n'))++i;
        if(i>=line.size())break;
        size_t j=i;while(j<line.size()&&line[j]!=' '&&line[j]!='\t'&&line[j]!='\r'&&line[j]!='\n')++j;
        w.push_back({i,line.substr(i,j-i)});i=j;}
    return w;}
std::string qt(const std::u16string& t){return "\""+utf8(t)+"\"";}
std::string bitList(const std::vector<uint32_t>& v){
    if(v.empty())return "none";
    std::string s;for(size_t i=0;i<v.size();++i)s+=(i?",":"")+hex(v[i]);
    return s;}
}

const std::vector<Pin>& pins(){
    static const std::vector<Pin> p={
        {InfoAddRva,{0x44,0x88,0x4c,0x24,0x20,0x44,0x89,0x44,0x24,0x18,0x48,0x89,0x54,0x24,0x10,0x53},"info-log add"},
        {MakeStringRva,{0x40,0x53,0x48,0x83,0xec,0x20,0x45,0x33,0xc0,0x48,0x8b,0xd9,0x4c,0x89,0x01,0x66},"string from UTF-16"},
        {ReleaseRva,{0x48,0x8b,0x09,0xb8,0xff,0xff,0xff,0xff,0xf0,0x0f,0xc1,0x01,0x83,0xf8,0x01,0x0f},"string release"},
        {TimerAlloc0,{0x48,0x89,0x5c,0x24,0x18,0x56,0x48,0x83,0xec,0x20,0x48,0x8d,0x71,0x20,0x48,0x89},"timer allocator 0"},
        {TimerAlloc1,{0x48,0x89,0x5c,0x24,0x18,0x56,0x48,0x83,0xec,0x20,0x48,0x8d,0x71,0x30,0x48,0x89},"timer allocator 1"},
        {TimerPurpose,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x83,0xc1,0x08,0x48,0x8b,0xda,0xe8,0x6e,0xfd},"timer purpose text"},
        {TimerShow,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x80},"timer show"},
        {TimerRemove,{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x83,0x39,0x00,0x48,0x8b,0xf9,0x74,0x22,0x48},"timer remove"},
        {GuideShowRva,{0x48,0x83,0xec,0x68,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89},"ShowOperationGuide"},
        {GuideHideRva,{0x48,0x89,0x5c,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x0f,0xb6,0xda,0x48,0x8b,0xf9},"HideOperationGuide"},
        {SetTextRva,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48},"HUD text set"},
        {SubtitleRva,{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x40,0xc5,0xf8,0x29,0x74,0x24,0x30},"ShowPrototypeSubtitle"},
        {0x3055f40,{0x48,0x8b,0xc4,0x48,0x89,0x58,0x10,0x48,0x89,0x70,0x18,0x57,0x48,0x81,0xec,0xa0,0x01,0x00,0x00,0xc5,0xf8,0x29,0x70,0xe8},"ShowCommonTelop"},
        {0x3054b10,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x0f,0xb6,0xda,0x8b,0xf9,0xe8,0x7c,0xda,0xfb,0xff},"HideTelop"},
        // G: the HUD canvas.
        {PreUpdateOriginal,{0xc2,0x00,0x00},"the info log's pre-update (ret)"},
        {TextResCtorRva,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,-1,-1,-1,-1},"HUDTextResource constructor"},
        {StringCopyRva,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48},"String copy"},
        {FactoryRva,{0x40,0x55,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x58,0x48,0x8b,0x01,0x48,0x8b,0xea},"HUD element factory"},
        {AddRootRva,{0x48,0x63,0xc2,0x48,0x81,0xc1,0x58,0x1e,0x00,0x00,0x48,0xc1,0xe0,0x04,0x49,0x8b},"HUD draw root add"},
        {RemoveRootRva,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x63,0xda,0x49,0x8b,0xd0,0x48,0xc1,0xe3,0x04},"HUD draw root remove"},
        {ShowElementRva,{0x48,0x8b,0xc4,0x53,0x55,0x48,0x83,0xec,0x58,0x0f,0xb6,0xea,0xc5,0xf8,0x29,0x78},"HUD element show"},
        {CloneRva,{0x48,0x8b,0xc2,0x4c,0x8b,0xc1,0x48,0x8b,0x51,0x30,0x48,0x8b,0xc8,0xe9,-1,-1,-1,-1},"HUD child from a resource"},
        {RemoveChildRva,{0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x41,0x48},"HUD child remove"},
        {PositionRva,{0xc5,0xf8,0x10,0x02,0xc5,0xf8,0xc2,0x89,0xf0,0x00,0x00,0x00,0x00,0xc5,0xf9,0xd7},"HUD element position"},
        // Menus and input locks.
        {OpenPageRva,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,0x55},"open menu page"},
        {MenuResourceRva,{0x40,0x56,0x48,0x83,0xec,0x20,0x48,0x8b,0x81,0x88,0x03,0x00,0x00,0x48,0x8b,0xf1},"menu resource"},
        {CopyRecordRva,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x48,0x89,0x7c,0x24,0x18,0x4c},"dialogue record copy"},
        {FactContextRva,{0x48,0x8d,0x05,-1,-1,-1,-1,0xc3},"fact context"},
        {SetFactRva,{0x48,0x85,0xc9,0x0f,0x84,0x67,0x01,0x00,0x00,0x55,0x57,0x48,0x83,0xec,0x68,0x48},"fact set"},
        {BusyRva,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x84,0xd2,0x75,0x66,0x48,0x8b,0x91},"UI busy test"},
        {FillRecordRva,{0x40,0x53,0x48,0x83,0xec,0x20,0x41,0x0f,0xb6,0xc0,0x48,0x8b,0xda,0x44,0x88,0x42},"dialogue record fill"},
        {EmptyStringRva,{0xb8,0x01,0x00,0x00,0x00,0xf0,0x0f,0xc1,0x05,-1,-1,-1,-1,0x48,0x8d,0x15},"empty string"},
        {AssignRva,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x8b,0xfa},"string assign"},
        {AssignCharsRva,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x49,0xc7,0xc0,0xff,0xff,0xff,0xff},"string assign from chars"},
        {PauseOpenRva,{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0xe8,-1,-1,-1,-1,0x33,0xd2},"pause menu opener"},
        {QuitMenuRva,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x30,0x48,0x8b,0xf9,0x48,0x8d,0x0d},"quit menu"},
        {FocusedRva,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48},"focused index"},
        {ChildRva,{0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x49},"data tree child"},
        {DecideThunk,{0xe9,0xab,0x59,0x01,0x00},"OnDecide thunk"},
        {DsFillRva,{0x4c,0x8b,0xdc,0x55,0x41,0x54,0x49,0x8d,0x6b,0xa1,0x48,0x81,0xec,0xb8,0x00,0x00},"dialogue DataSource fill"},
        {LockAllRva,{0x40,0x55,0x48,0x8d,0x6c,0x24,0xa9,0x48,0x81,0xec,0xb0,0x00,0x00,0x00,0x48,0x8b},"input lock (all)"},
        {LockMaskRva,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48},"input lock (mask)"},
        {UnlockRva,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48},"input unlock"}};
    return p;}
std::string checkPins(const discovery::Sampler& s,uint64_t base){
#ifndef MUTANT_UIPROBE_PINS
    for(const auto& p:pins()){
        std::vector<uint8_t> got(p.bytes.size());
        if(!s.read(base+p.rva,got.data(),got.size()))return std::string(p.name)+" is not readable";
        for(size_t i=0;i<got.size();++i)if(p.bytes[i]>=0&&got[i]!=uint8_t(p.bytes[i]))return std::string(p.name)+" ("+hex(p.rva)+") differs from build 13300582";}
#else
    (void)s;(void)base;
#endif
    return {};}

const char* usage(){
    return "uiprobe state | caption [TEXT|off] | info COLOUR|all [TEXT] | timer show KIND SECONDS [TEXT]|off|dump | "
           "guide show FUNCTION STYLE SECONDS [TEXT]|off|dump | tracker read|watch SECONDS|set I J TEXT | ds find [VTABLE]|dump [ADDR] [MAX] | "
           "subtitle [SECONDS] [TEXT] | input SECONDS|off | hud state|dump [MAX]|show LAYER [TEXT]|text TEXT|count SECONDS|off|life SECONDS|fields [ADDR]|"
           "set [clone] KEY=V[,V..]..|clone root|infolog [TEXT]|clone off | "
           "pause | dialog open PAUSE ROWS [TEXT]|close|read | pausemenu | lock all|dpad|none SECONDS|off | bridge on|off|read (each then the stamp)";}
const char* refusal(const Gate& g){
#ifndef MUTANT_UIPROBE_GATE
    if(g.release)return "refused in a release build (lab only)";
#endif
    if(!g.lab)return "needs puppet_probe (the lab's command files)";
    return "";}

std::optional<std::u16string> utf16(const std::string& in){
    std::string t;t.reserve(in.size());
    for(size_t i=0;i<in.size();++i){if(in[i]=='\\'&&i+1<in.size()&&in[i+1]=='n'){t+='\n';++i;}else t+=in[i];}
    std::u16string out;
    for(size_t i=0;i<t.size();){
        const auto c=static_cast<unsigned char>(t[i]);char32_t cp=0;size_t n=0;
        if(c<0x80){cp=c;n=1;}else if((c&0xe0)==0xc0){cp=c&0x1f;n=2;}else if((c&0xf0)==0xe0){cp=c&0x0f;n=3;}else if((c&0xf8)==0xf0){cp=c&0x07;n=4;}else return std::nullopt;
        if(i+n>t.size())return std::nullopt;
        for(size_t k=1;k<n;++k){const auto d=static_cast<unsigned char>(t[i+k]);if((d&0xc0)!=0x80)return std::nullopt;cp=(cp<<6)|(d&0x3f);}
        if((n==2&&cp<0x80)||(n==3&&cp<0x800)||(n==4&&cp<0x10000)||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))return std::nullopt;
#ifndef MUTANT_UIPROBE_TEXT
        if((cp<0x20&&cp!='\n')||cp==0x7f)return std::nullopt;
#endif
        if(cp>=0x10000){cp-=0x10000;out+=char16_t(0xd800+(cp>>10));out+=char16_t(0xdc00+(cp&0x3ff));}else out+=char16_t(cp);
        i+=n;}
    return out;}
std::string utf8(const std::u16string& in){
    std::string out;
    for(size_t i=0;i<in.size();++i){
        char32_t cp=in[i];
        if(cp>=0xd800&&cp<0xdc00&&i+1<in.size()&&in[i+1]>=0xdc00&&in[i+1]<0xe000){cp=0x10000+((cp-0xd800)<<10)+(in[i+1]-0xdc00);++i;}
        else if(cp>=0xd800&&cp<0xe000)cp='?';
        if(cp=='\n'){out+="\\n";continue;}
        if(cp<0x20||cp==0x7f||cp=='"'){out+='?';continue;}
        if(cp<0x80)out+=char(cp);
        else if(cp<0x800){out+=char(0xc0|(cp>>6));out+=char(0x80|(cp&0x3f));}
        else if(cp<0x10000){out+=char(0xe0|(cp>>12));out+=char(0x80|((cp>>6)&0x3f));out+=char(0x80|(cp&0x3f));}
        else{out+=char(0xf0|(cp>>18));out+=char(0x80|((cp>>12)&0x3f));out+=char(0x80|((cp>>6)&0x3f));out+=char(0x80|(cp&0x3f));}}
    return out;}

std::optional<Command> parse(const std::string& line,const std::string& stamp){
    if(stamp.empty())return std::nullopt;
    auto w=words(line);
    if(w.size()<3||w[0].text!="uiprobe"||w.back().text!=stamp)return std::nullopt;
    const size_t end=w.back().at;w.pop_back();
    Command c;const std::string& v=w[1].text;
    // The raw text from word k to the stamp (markup keeps its own spacing).
    auto rest=[&](size_t k,size_t limit)->std::optional<std::u16string>{
        if(k>=w.size())return std::u16string();
        std::string t=line.substr(w[k].at,end-w[k].at);while(!t.empty()&&(t.back()==' '||t.back()=='\t'))t.pop_back();
        auto u=utf16(t);if(!u||u->size()>limit)return std::nullopt;return u;};
    auto text=[&](size_t k,size_t limit=MaxText)->bool{auto t=rest(k,limit);if(!t)return false;c.text=*t;c.textGiven=!t->empty();return true;};
    if(v=="state"){if(w.size()!=2)return std::nullopt;c.verb=Verb::State;return c;}
    if(v=="caption"){c.verb=Verb::Caption;
        if(w.size()==3&&w[2].text=="off"){c.mode=Mode::Off;return c;}
        if(!text(2))return std::nullopt;
        return c;}
    if(v=="info"){c.verb=Verb::Info;if(w.size()<3)return std::nullopt;
        if(w[2].text=="all")c.mode=Mode::All;
        else{const auto n=number(w[2].text);if(!n||*n>15)return std::nullopt;c.colour=uint32_t(*n);}
        if(!text(3)||c.text.size()>MaxInfoText)return std::nullopt;
        return c;}
    if(v=="timer"){c.verb=Verb::Timer;if(w.size()<3)return std::nullopt;const auto& m=w[2].text;
        if(m=="off"&&w.size()==3){c.mode=Mode::Off;return c;}
        if(m=="dump"&&w.size()==3){c.mode=Mode::Dump;return c;}
        if(m!="show"||w.size()<5)return std::nullopt;
        const auto k=number(w[3].text);const auto sec=seconds(w[4].text);if(!k||*k>1||!sec)return std::nullopt;
        c.kind=uint32_t(*k);c.seconds=*sec;if(!text(5))return std::nullopt;return c;}
    if(v=="guide"){c.verb=Verb::Guide;if(w.size()<3)return std::nullopt;const auto& m=w[2].text;
        if(m=="off"&&w.size()==3){c.mode=Mode::Off;return c;}
        if(m=="dump"&&w.size()==3){c.mode=Mode::Dump;return c;}
        if(m!="show"||w.size()<6)return std::nullopt;
        const auto f=number(w[3].text),st=number(w[4].text);const auto sec=seconds(w[5].text);
        if(!f||*f>MaxFunction||!st||*st>MaxStyle||!sec)return std::nullopt;
        c.function=uint32_t(*f);c.style=uint32_t(*st);c.seconds=*sec;if(!text(6))return std::nullopt;return c;}
    if(v=="tracker"){c.verb=Verb::Tracker;if(w.size()<3)return std::nullopt;const auto& m=w[2].text;
        if(m=="read"&&w.size()==3){c.mode=Mode::Read;return c;}
        if(m=="watch"&&w.size()==4){const auto sec=seconds(w[3].text);if(!sec)return std::nullopt;c.mode=Mode::Watch;c.seconds=*sec;return c;}
        if(m=="set"&&w.size()>=6){const auto i=number(w[3].text),j=number(w[4].text);
            if(!i||*i>=uint64_t(Missions)||!j||*j>=uint64_t(Todos))return std::nullopt;
            c.mode=Mode::Set;c.mission=uint32_t(*i);c.todo=uint32_t(*j);if(!text(5)||!c.textGiven)return std::nullopt;return c;}
        return std::nullopt;}
    if(v=="ds"){c.verb=Verb::Ds;if(w.size()<3)return std::nullopt;const auto& m=w[2].text;
        if(m=="find"&&w.size()<=4){c.mode=Mode::Find;c.address=OrdersVtable;
            if(w.size()==4){const auto a=number(w[3].text);if(!a||!*a||*a>=0x10000000)return std::nullopt;c.address=*a;}
            return c;}
        if(m=="dump"&&w.size()<=5){c.mode=Mode::Dump;
            if(w.size()>=4){const auto a=number(w[3].text);if(!a||!pointerLike(*a))return std::nullopt;c.address=*a;}
            if(w.size()==5){const auto n=number(w[4].text);if(!n||!*n||*n>MaxNodes)return std::nullopt;c.max=size_t(*n);}
            return c;}
        return std::nullopt;}
    if(v=="subtitle"){c.verb=Verb::Subtitle;c.seconds=5;size_t k=2;
        if(w.size()>2){if(const auto sec=seconds(w[2].text)){c.seconds=*sec;k=3;}}
        if(!text(k))return std::nullopt;
        return c;}
    if(v=="input"){c.verb=Verb::Input;if(w.size()!=3)return std::nullopt;
        if(w[2].text=="off"){c.mode=Mode::Off;return c;}
        const auto sec=seconds(w[2].text);if(!sec)return std::nullopt;c.mode=Mode::Watch;c.seconds=*sec;return c;}
    if(v=="hud"){c.verb=Verb::Hud;if(w.size()<3)return std::nullopt;const auto& m=w[2].text;
        if(m=="state"&&w.size()==3){c.mode=Mode::Read;return c;}
        if(m=="off"&&w.size()==3){c.mode=Mode::Off;return c;}
        if(m=="dump"&&w.size()<=4){c.mode=Mode::Dump;c.max=DefaultHudNodes;
            if(w.size()==4){const auto n=number(w[3].text);if(!n||!*n||*n>MaxHudNodes)return std::nullopt;c.max=size_t(*n);}
            return c;}
        if(m=="show"&&w.size()>=4){const auto l=number(w[3].text);if(!l||*l>=uint64_t(Layers))return std::nullopt;c.mode=Mode::Show;c.layer=int(*l);
            if(!text(4,MaxHudText))return std::nullopt;
            return c;}
        if(m=="text"&&w.size()>=4){c.mode=Mode::Set;if(!text(3,MaxHudText)||!c.textGiven)return std::nullopt;return c;}
        if((m=="count"||m=="life")&&w.size()==4){const auto sec=seconds(w[3].text);if(!sec)return std::nullopt;c.mode=m=="count"?Mode::Count:Mode::Watch;c.seconds=*sec;return c;}
        if(m=="fields"&&w.size()<=4){c.mode=Mode::Fields;
            if(w.size()==4){const auto a=number(w[3].text);if(!a||!pointerLike(*a))return std::nullopt;c.address=*a;}
            return c;}
        if(m=="set"&&w.size()>=4){c.mode=Mode::Tune;size_t k=3;if(w[3].text=="clone"){c.clone=true;k=4;}
            if(k>=w.size())return std::nullopt;
            for(;k<w.size();++k){const auto& t=w[k].text;const auto eq=t.find('=');if(eq==std::string::npos||eq==0)return std::nullopt;
                Tweak tw;tw.key=t.substr(0,eq);
                static const std::map<std::string,int> arity{{"pos",2},{"size",2},{"show",1},{"vis",1},{"anc",1},{"dirty",1},{"alpha",1},{"fade",1},{"opacity",1},{"snap",1},{"units",4}};
                const auto a=arity.find(tw.key);if(a==arity.end())return std::nullopt;
                std::string rest=t.substr(eq+1);size_t at=0;
                while(tw.n<4){const auto comma=rest.find(',',at);const std::string part=rest.substr(at,comma==std::string::npos?std::string::npos:comma-at);
                    char* e=nullptr;const float f=std::strtof(part.c_str(),&e);if(part.empty()||!e||*e||!std::isfinite(f)||std::fabs(f)>100000.f)return std::nullopt;
                    tw.v[size_t(tw.n++)]=f;if(comma==std::string::npos)break;at=comma+1;}
                if(tw.n!=a->second)return std::nullopt;
                c.tweaks.push_back(tw);}
            return c;}
        if(m=="boxed"&&w.size()==4&&(w[3].text=="on"||w[3].text=="off")){c.mode=Mode::Boxed;c.all=w[3].text=="on";return c;}
        if(m=="clone"&&w.size()>=4){c.mode=Mode::Clone;
            if(w[3].text=="off"&&w.size()==4){c.clone=false;c.mode=Mode::Clone;c.all=true;return c;}   // all: off
            if(w[3].text=="root")c.parent=0;else if(w[3].text=="infolog")c.parent=1;else return std::nullopt;
            if(!text(4,MaxHudText))return std::nullopt;
            return c;}
        return std::nullopt;}
    if(v=="pause"){if(w.size()!=2)return std::nullopt;c.verb=Verb::Pause;return c;}
    if(v=="pausemenu"){if(w.size()!=2)return std::nullopt;c.verb=Verb::PauseMenu;return c;}
    if(v=="dialog"){c.verb=Verb::Dialog;if(w.size()<3)return std::nullopt;const auto& m=w[2].text;
        if(m=="close"&&w.size()==3){c.mode=Mode::Off;return c;}
        if(m=="read"&&w.size()==3){c.mode=Mode::Read;return c;}
        if(m!="open"||w.size()<5)return std::nullopt;
        const auto p=number(w[3].text),r=number(w[4].text);if(!p||*p>1||!r||!*r||*r>MaxDialogRows)return std::nullopt;
        c.mode=Mode::Show;c.pause=*p==1;c.rows=uint32_t(*r);if(!text(5))return std::nullopt;return c;}
    if(v=="lock"){c.verb=Verb::Lock;if(w.size()==3&&w[2].text=="off"){c.mode=Mode::Off;return c;}
        if(w.size()!=4||(w[2].text!="all"&&w[2].text!="dpad"&&w[2].text!="none"))return std::nullopt;
        const auto sec=seconds(w[3].text);if(!sec)return std::nullopt;c.mode=Mode::Show;c.all=w[2].text=="all";c.control=w[2].text=="none";c.seconds=*sec;return c;}
    if(v=="bridge"){c.verb=Verb::Bridge;if(w.size()!=3)return std::nullopt;const auto& m=w[2].text;
        if(m=="on")c.mode=Mode::Show;else if(m=="off")c.mode=Mode::Off;else if(m=="read")c.mode=Mode::Read;else return std::nullopt;
        return c;}
    return std::nullopt;}

std::vector<uint8_t> guideImage(uint64_t at,uint64_t base,const GuideSpec& g){
    if(g.text.size()>0xffff)return {};
    std::vector<uint8_t> b(BytesAt+g.text.size(),0);
    auto put=[&](size_t o,auto v){std::memcpy(b.data()+o,&v,sizeof v);};
#ifndef MUTANT_UIPROBE_REFCOUNT
    const uint32_t refs=RefCount;
#else
    const uint32_t refs=0;
#endif
    // The group (DSUIOperationGuideHUDTableGroupResource, 0x60).
    put(GroupAt+0x00,uint64_t(base+GroupVtable));put(GroupAt+0x18,refs);
    put(GroupAt+0x20,int32_t(1));put(GroupAt+0x24,int32_t(1));put(GroupAt+0x28,uint64_t(at+ArrayAt));   // Items
    put(GroupAt+0x30,0.0f);put(GroupAt+0x34,g.seconds);                       // DelaySec, DisplaySec
    put(GroupAt+0x38,uint32_t(0));put(GroupAt+0x3c,PriorityCommon);put(GroupAt+0x40,uint32_t(0));   // StyleType STRONG, PriorityType, PriorityWeight
    // The item (DSUIOperationGuideHUDTableItemResource, 0x40): PrimaryIcon, SecondaryIcon {-1,0} as its constructor, the text.
    put(ItemAt+0x00,uint64_t(base+ItemVtable));put(ItemAt+0x18,refs);
    put(ItemAt+0x20,g.function);put(ItemAt+0x24,g.style);put(ItemAt+0x28,uint32_t(0xffffffffu));put(ItemAt+0x2c,uint32_t(0));
    put(ItemAt+0x30,uint64_t(at+TextAt));
    // The text (LocalizedTextResource, 0x38): UTF-8 bytes and their length, read by 0x1debd70.
    put(TextAt+0x00,uint64_t(base+TextVtable));put(TextAt+0x18,refs);put(TextAt+0x20,uint64_t(at+BytesAt));
#ifndef MUTANT_UIPROBE_TEXTLEN
    put(TextAt+0x28,uint16_t(g.text.size()));
#else
    put(TextAt+0x28,uint16_t(g.text.size()/2));
#endif
    put(ArrayAt,uint64_t(at+ItemAt));
    std::memcpy(b.data()+BytesAt,g.text.data(),g.text.size());
    return b;}

std::optional<std::u16string> uiString(const discovery::Sampler& s,uint64_t holder){
    const auto p=rd<uint64_t>(s,holder);if(!p)return std::nullopt;
    if(!*p)return std::u16string();
    if(!pointerLike(*p))return std::nullopt;
    const auto n=rd<int32_t>(s,*p+8);if(!n||*n<0||size_t(*n)>MaxStringRead)return std::nullopt;
    std::u16string t(size_t(*n),u'\0');if(*n&&!s.read(*p+0x10,t.data(),size_t(*n)*2))return std::nullopt;
    return t;}

namespace {
std::optional<uint64_t> player0(const discovery::Sampler& s,uint64_t base,std::string& why){
    const auto M=ptrAt(s,base+PlayerManager);if(!M){why="no player manager";return std::nullopt;}
    const auto n=rd<int32_t>(s,*M+ManagerCount);const auto list=ptrAt(s,*M+ManagerList);
    if(!n||*n<1||*n>16||!list){why="the player list does not read";return std::nullopt;}
    for(int32_t i=0;i<*n;++i){const auto p=ptrAt(s,*list+8ull*uint64_t(i));if(!p)continue;const auto k=rd<uint32_t>(s,*p+PlayerNumber);if(k&&*k==0)return p;}
    why="no player 0";return std::nullopt;}
}
std::optional<uint64_t> canvas(const discovery::Sampler& s,uint64_t base,std::string& why){
    const auto P=player0(s,base,why);if(!P)return std::nullopt;
    const auto V=ptrAt(s,*P+PlayerView);if(!V){why="no player view";return std::nullopt;}
    const auto H=ptrAt(s,*V+ViewHud);if(!H){why="no HUD menu";return std::nullopt;}
    return H;}
std::optional<uint64_t> controller(const discovery::Sampler& s,uint64_t base,std::string& why){
    const auto P=player0(s,base,why);if(!P)return std::nullopt;
    const auto link=ptrAt(s,*P+PlayerLink);if(!link){why="no player link (+0x70)";return std::nullopt;}
    const auto c=ptrAt(s,*link+LinkController);if(!c||*c<ControllerBack){why="no controller (+0x330)";return std::nullopt;}
    return *c-ControllerBack;}
std::optional<uint64_t> hudLogic(const discovery::Sampler& s,uint64_t base,uint64_t vtable,std::string& why){
    const auto H=canvas(s,base,why);if(!H)return std::nullopt;
    const auto c=rd<int32_t>(s,*H+HudLogicCount);const auto a=ptrAt(s,*H+HudLogics);
    if(!c||*c<0||*c>512||(*c&&!a)){why="the HUD logic array does not read";return std::nullopt;}
    for(int32_t i=0;i<*c;++i){const auto L=ptrAt(s,*a+8ull*uint64_t(i));if(!L)continue;const auto v=rd<uint64_t>(s,*L);if(v&&*v==base+vtable)return L;}
    why="no HUD logic with vtable "+hex(vtable)+" among "+std::to_string(*c);return std::nullopt;}

uint64_t todoElement(uint64_t L,uint32_t i,uint32_t j,bool bg){return L+TrackerTodo+MissionStride*i+TodoStride*j+(bg?TodoBg:TodoText);}
std::vector<TrackerLine> trackerLines(const discovery::Sampler& s,uint64_t base,uint64_t L,int32_t& state){
    state=rd<int32_t>(s,L+TrackerState).value_or(-1);
    std::vector<TrackerLine> out;
    auto one=[&](const std::string& where,uint64_t slot){
        TrackerLine t;t.where=where;const auto el=ptrAt(s,slot);
        if(!el){t.text="(none)";out.push_back(t);return;}
        t.element=*el;const auto v=rd<uint64_t>(s,*el);
        if(!v||*v!=base+HudTextVtable){t.text="(not HUDText)";out.push_back(t);return;}
        const auto u=uiString(s,*el+TextString);t.text=u?utf8(*u):"(unreadable)";out.push_back(t);};
    one("episode",L+0x6b8);one("large",L+0x6c8);one("middle",L+0x6d8);one("others",L+0x6f0);
    for(uint32_t i=0;i<uint32_t(Missions);++i){
        const std::string m="m"+std::to_string(i);
        one(m+".name",L+TrackerMission+MissionStride*i+MissionName);one(m+".name_bg",L+TrackerMission+MissionStride*i+MissionNameBg);
        const auto n=rd<int32_t>(s,L+TrackerTodoCount+MissionStride*i);
        TrackerLine c;c.where=m+".todos";c.text=n?std::to_string(*n):"(unreadable)";out.push_back(c);
        for(uint32_t j=0;j<uint32_t(Todos);++j){one(m+".t"+std::to_string(j),todoElement(L,i,j,false));one(m+".t"+std::to_string(j)+"_bg",todoElement(L,i,j,true));}}
    return out;}

bool timerListed(const discovery::Sampler& s,uint64_t T,uint64_t e){
    if(!e)return false;
    for(auto off:TimerLists){
        const auto n=rd<int32_t>(s,T+off);const auto a=ptrAt(s,T+off+8);
        if(!n||*n<=0||uint32_t(*n)>MaxTimerList||!a)continue;
        for(int32_t i=0;i<*n;++i){const auto v=rd<uint64_t>(s,*a+8ull*uint64_t(i));if(v&&*v==e)return true;}}
    return false;}

bool looksLikeDataSource(const discovery::Sampler& s,uint64_t ds){
#ifdef MUTANT_UIPROBE_DS_CHECK
    (void)s;return ds!=0;
#else
    const auto top=ptrAt(s,ds+DsTop);if(!top)return false;
    const auto h=rd<uint32_t>(s,*top+NodeHash);const auto parent=rd<uint64_t>(s,*top+NodeParent);
    return h&&*h==TopHash&&parent&&*parent==ds+DsRoot;
#endif
}
std::vector<std::string> dumpTree(const discovery::Sampler& s,uint64_t ds,size_t max){
    std::vector<std::string> out;size_t nodes=0,unreadable=0,valued=0;bool truncated=false;
    struct Item {uint64_t node;size_t depth;std::string path;int32_t index;};
    std::vector<Item> stack{{ds+DsRoot,0,"root",0}};
    while(!stack.empty()){
        const Item it=stack.back();stack.pop_back();
#ifndef MUTANT_UIPROBE_NODES
        if(nodes>=max){truncated=true;break;}
#endif
        ++nodes;
        const auto h=rd<uint32_t>(s,it.node+NodeHash);const auto n=rd<int32_t>(s,it.node+NodeCount);const auto kids=rd<uint64_t>(s,it.node+NodeChildren);
        const auto cache=rd<uint32_t>(s,it.node+NodeCache);const auto has=rd<uint8_t>(s,it.node+NodeHasValue);
        if(!h||!n||!kids){++unreadable;out.push_back("UIPROBE ds node d="+std::to_string(it.depth)+" path="+it.path+" at="+hex(it.node)+" unreadable");continue;}
        std::string line="UIPROBE ds node d="+std::to_string(it.depth)+" path="+it.path+" i="+std::to_string(it.index)+" hash="+hex(*h)+" kids="+std::to_string(*n)+
            " cache="+hex(cache.value_or(0));
        if(has&&*has){++valued;const auto v=uiString(s,it.node+NodeValue);line+=" value="+(v?qt(*v):std::string("(unreadable)"));}
        out.push_back(line);
        if(*n<0||size_t(*n)>MaxChildren||it.depth+1>MaxDepth||(*n&&!pointerLike(*kids))){if(*n){truncated=true;}continue;}
        for(int32_t i=*n-1;i>=0;--i){const auto k=ptrAt(s,*kids+8ull*uint64_t(i));if(!k){++unreadable;continue;}
            const auto kh=rd<uint32_t>(s,*k+NodeHash);
            stack.push_back({*k,it.depth+1,it.path+"/"+hex(kh.value_or(0)).substr(2),i});}}
    out.push_back("UIPROBE ds end at="+hex(ds)+" nodes="+std::to_string(nodes)+" valued="+std::to_string(valued)+" unreadable="+std::to_string(unreadable)+
        " truncated="+(truncated?"1":"0"));
    return out;}

BitChange diffBits(const std::array<uint32_t,InputWords>& a,const std::array<uint32_t,InputWords>& b){
    BitChange c;
    for(size_t w=0;w<InputWords;++w){
        const uint32_t x=a[w]^b[w];if(!x)continue;
        for(uint32_t k=0;k<32;++k)if(x&(1u<<k)){
            if(b[w]&(1u<<k))c.on.push_back(uint32_t(w*32+k));
#ifndef MUTANT_UIPROBE_DIFF
            else c.off.push_back(uint32_t(w*32+k));
#endif
        }}
    return c;}

std::string lockTable(const discovery::Sampler& s,uint64_t pc){
    std::string out;
    for(int i=0;i<LockCount;++i){
        const uint64_t slot=pc+LockSlots+LockStride*uint64_t(i);const auto used=rd<uint8_t>(s,slot+LockInUse);
        out+=(i?" [":"[")+std::to_string(i)+" ";
        if(!used){out+="?]";continue;}
        if(!*used){out+="free]";continue;}
        std::array<uint32_t,InputWords> m{};const bool ok=s.read(slot+4,m.data(),sizeof m);int bits=0;for(auto v:m)for(int k=0;k<32;++k)bits+=(v>>k)&1;
        out+="id="+hex(rd<uint32_t>(s,slot).value_or(0))+" intA="+std::to_string(rd<int32_t>(s,slot+LockIntA).value_or(0))+" bits="+(ok?std::to_string(bits):std::string("?"))+"]";}
    return out;}
std::array<uint32_t,InputWords> lockMask(bool all){
    std::array<uint32_t,InputWords> m{};
    if(all){for(size_t i=0;i+1<InputWords;++i)m[i]=0xffffffffu;m[InputWords-1]=0x7ffu;return m;}
    for(uint32_t f:{0x1cu,0x1du,0x1eu,0x1fu,0x74u,0x75u,0x76u,0x77u})m[f>>5]|=1u<<(f&31);
    return m;}
std::string pauseState(const discovery::Sampler& s,uint64_t base){
    std::string out;
    const auto gs=ptrAt(s,base+GameStateGlobal);const auto bits=gs?rd<uint64_t>(s,*gs+GameStateBits):std::nullopt;
    out+="system_pause="+(bits?std::to_string((*bits&SystemPauseBit)?1:0):std::string("?"))+" gamestate="+(bits?hex(*bits):std::string("?"));
    const auto gm=ptrAt(s,base+GameModuleGlobal);const auto cnt=gm?rd<int32_t>(s,*gm+PauseCounter):std::nullopt;const auto sc=gm?rd<float>(s,*gm+TimeScale):std::nullopt;
    out+=" pause_counter="+(cnt?std::to_string(*cnt):std::string("?"))+" time_scale="+(sc?num(*sc):std::string("?"));
    const auto U=ptrAt(s,base+HubGlobal);
    if(U){const auto cur=rd<uint64_t>(s,*U+HubMenuCurrent),pend=rd<uint64_t>(s,*U+HubMenuPending);const auto dlg=ptrAt(s,*U+HubDialog);const auto up=dlg?rd<uint8_t>(s,*dlg+DlgUp):std::nullopt;
        out+=" menu_current="+(cur?hex(*cur):std::string("?"))+" menu_pending="+(pend?hex(*pend):std::string("?"))+" dialogue="+(dlg?hex(*dlg):std::string("none"))+
             " dialogue_up="+(up?std::to_string(*up):std::string("?"));}
    else out+=" hub=none";
    return out;}

// ---- G: the HUD canvas ----
namespace {
std::string resName(const discovery::Sampler& s,uint64_t res){
    const auto p=ptrAt(s,res+ResName);if(!p)return "?";
    std::string out;
    for(uint64_t at=*p;out.size()<96;at+=16){
        char b[16];if(!s.read(at,b,16)){for(int i=0;i<16&&out.size()<96;++i){char ch;if(!s.read(at+uint64_t(i),&ch,1))return out;if(!ch)return out;out+=(ch>=0x20&&ch<0x7f&&ch!='"')?ch:'?';}continue;}
        for(char ch:b){if(!ch)return out;out+=(ch>=0x20&&ch<0x7f&&ch!='"')?ch:'?';}}
    return out;}
std::string className(uint64_t base,uint64_t vt){
    const uint64_t r=vt-base;
    if(r==HudTextVtable)return "cls=HUDText";
    if(r==VtHudImage)return "cls=HUDImage";
    if(r==VtHudLayer)return "cls=HUDLayer";
    if(r==VtHudElement)return "cls=HUDElement";
    if(r==VtHudShader)return "cls=HUDShader";
    return vt>base&&r<0x10000000?"vt=+"+hex(r):"vt="+hex(vt);}
}
std::vector<std::string> hudTree(const discovery::Sampler& s,uint64_t base,uint64_t H,size_t max,const char* from){
    std::vector<std::string> out;
    int32_t roots[Layers]={0,0};for(int L=0;L<Layers;++L)roots[L]=rd<int32_t>(s,H+CanvasRoots+LayerStride*uint64_t(L)).value_or(-1);
    out.push_back(std::string("UIPROBE hud tree from=")+from+" canvas="+hex(H)+" roots0="+std::to_string(roots[0])+" roots1="+std::to_string(roots[1])+
        " texts="+std::to_string(rd<int32_t>(s,H+CanvasTexts).value_or(-1)));
    struct Item {uint64_t el;int layer,root;size_t depth;};
    std::vector<uint64_t> seen;size_t nodes=0,repeats=0;bool truncated=false;
    for(int L=0;L<Layers&&!truncated;++L){
        const auto data=ptrAt(s,H+CanvasRoots+LayerStride*uint64_t(L)+8);if(!data||roots[L]<=0||roots[L]>4096)continue;
        for(int32_t r=0;r<roots[L]&&!truncated;++r){
            const auto top=ptrAt(s,*data+8ull*uint64_t(r));if(!top)continue;
            std::vector<Item> stack{{*top,L,r,0}};
            while(!stack.empty()){
                const Item it=stack.back();stack.pop_back();
                if(nodes>=max){truncated=true;break;}
#ifndef MUTANT_UIPROBE_HUDCYCLE
                if(std::find(seen.begin(),seen.end(),it.el)!=seen.end()){++repeats;continue;}
#endif
                seen.push_back(it.el);++nodes;
                const auto vt=rd<uint64_t>(s,it.el);const auto res=ptrAt(s,it.el+ElResource);
                float pos[2]={0,0},size[2]={0,0};const bool pr=s.read(it.el+ElPosition,pos,8),sr=s.read(it.el+ElSize,size,8);
                const auto vis=rd<uint8_t>(s,it.el+ElVisible),anc=rd<uint8_t>(s,it.el+ElAncestorsVisible);
                const auto alpha=rd<float>(s,it.el+ElAlpha),fade=rd<float>(s,it.el+ElFade);
                const auto n=rd<int32_t>(s,it.el+ElChildCount);const auto kids=ptrAt(s,it.el+ElChildren);
                std::string l="UIPROBE hud el L="+std::to_string(it.layer)+" r="+std::to_string(it.root)+" d="+std::to_string(it.depth)+" at="+hex(it.el)+" "+
                    (vt?className(base,*vt):std::string("vt=?"))+" res="+(res?hex(*res):std::string("0"))+" name=\""+(res?resName(s,*res):std::string())+"\""+
                    " pos="+(pr?num(pos[0])+","+num(pos[1]):std::string("?"))+" size="+(sr?num(size[0])+","+num(size[1]):std::string("?"))+
                    " vis="+(vis?std::to_string(*vis):std::string("?"))+"/"+(anc?std::to_string(*anc):std::string("?"))+
                    " alpha="+(alpha?num(*alpha):std::string("?"))+" fade="+(fade?num(*fade):std::string("?"))+" kids="+std::to_string(n.value_or(-1));
                if(vt&&*vt==base+HudTextVtable){const auto t=uiString(s,it.el+TextString);l+=" text="+(t?qt(*t):std::string("(unreadable)"));}
                out.push_back(l);
                if(!n||*n<=0||!kids||*n>4096||it.depth+1>MaxHudDepth)continue;
                for(int32_t i=*n-1;i>=0;--i){const auto k=ptrAt(s,*kids+8ull*uint64_t(i));if(k)stack.push_back({*k,it.layer,it.root,it.depth+1});}}}}
    out.push_back("UIPROBE hud tree end nodes="+std::to_string(nodes)+" repeats="+std::to_string(repeats)+" truncated="+(truncated?"1":"0"));
    return out;}
namespace {std::atomic<bool> boxedText{true};}
uint64_t textResourceWithStyle(const discovery::Sampler& s,uint64_t base,uint64_t H,const std::string& style,std::vector<std::string>* names){
    std::vector<uint64_t> seen;
    for(int L=0;L<Layers;++L){
        const uint64_t a=H+CanvasRoots+LayerStride*uint64_t(L);const auto n=rd<int32_t>(s,a);const auto data=ptrAt(s,a+8);
        if(!n||*n<=0||*n>4096||!data)continue;
        for(int32_t r=0;r<*n;++r){
            const auto top=ptrAt(s,*data+8ull*uint64_t(r));if(!top)continue;
            std::vector<std::pair<uint64_t,size_t>> stack{{*top,0}};
            while(!stack.empty()&&seen.size()<MaxHudNodes){
                const auto [el,depth]=stack.back();stack.pop_back();
                if(std::find(seen.begin(),seen.end(),el)!=seen.end())continue;
                seen.push_back(el);
                const auto vt=rd<uint64_t>(s,el);
                if(vt&&*vt==base+HudTextVtable){
                    const auto res=ptrAt(s,el+ElResource);
                    if(res&&*res){const auto sp=ptrAt(s,*res+TrStyle);char b[24]{};
                        if(sp&&*sp&&s.read(*sp,b,sizeof b-1)){
                            if(names&&std::find(names->begin(),names->end(),std::string(b))==names->end()&&names->size()<24)names->push_back(b);
                            if(style==b)return *res;}}}
                const auto k=rd<int32_t>(s,el+ElChildCount);const auto kids=ptrAt(s,el+ElChildren);
                if(!k||*k<=0||*k>4096||!kids||depth+1>MaxHudDepth)continue;
                for(int32_t i=*k-1;i>=0;--i){const auto c=ptrAt(s,*kids+8ull*uint64_t(i));if(c)stack.push_back({*c,depth+1});}}}}
    return 0;}
void setBoxedText(bool on){boxedText.store(on);}
uint64_t textOf(const discovery::Sampler& s,uint64_t root){
    const auto n=rd<int32_t>(s,root+ElChildCount);const auto data=ptrAt(s,root+ElChildren);
    if(n&&*n>0&&data){const auto c=ptrAt(s,*data);if(c&&*c)return *c;}
    return root;}
bool rootListed(const discovery::Sampler& s,uint64_t H,int layer,uint64_t el){
    if(layer<0||layer>=Layers||!el)return false;
    const uint64_t a=H+CanvasRoots+LayerStride*uint64_t(layer);const auto n=rd<int32_t>(s,a);const auto data=ptrAt(s,a+8);
    if(!n||*n<=0||*n>4096||!data)return false;
    for(int32_t i=0;i<*n;++i){const auto v=rd<uint64_t>(s,*data+8ull*uint64_t(i));if(v&&*v==el)return true;}
    return false;}
std::vector<Write> textResourceWrites(int32_t fontSize){
    std::vector<Write> w;
    auto put=[&](uint64_t at,auto v){std::vector<uint8_t> b(sizeof v);std::memcpy(b.data(),&v,sizeof v);w.push_back({at,b});};
    put(TrRefs,RefCount);
    put(TrSnap,uint32_t(5));                                                     // Center Top
    put(TrPosition,std::array<float,3>{0.f,190.f,0.f});
    put(TrSize,std::array<int32_t,2>{1200,320});
    put(TrFontSize,int32_t(fontSize>0&&fontSize<200?fontSize:36));
    put(TrMode,uint32_t(2));                                                     // WordWrap
    put(TrAlign,uint8_t(2));                                                     // Center
    return w;}
namespace {
std::string floats(const discovery::Sampler& s,uint64_t at,size_t n){
    std::string out;for(size_t i=0;i<n;++i){const auto v=rd<float>(s,at+4*i);out+=(i?",":"")+(v?num(*v):std::string("?"));}return out;}
std::string ints(const discovery::Sampler& s,uint64_t at,size_t n){
    std::string out;for(size_t i=0;i<n;++i){const auto v=rd<int32_t>(s,at+4*i);out+=(i?",":"")+(v?std::to_string(*v):std::string("?"));}return out;}
std::string byteAt(const discovery::Sampler& s,uint64_t at){const auto v=rd<uint8_t>(s,at);return v?std::to_string(*v):std::string("?");}
std::string qwordAt(const discovery::Sampler& s,uint64_t at){const auto v=rd<uint64_t>(s,at);return v?hex(*v):std::string("?");}
// Where el's top ancestor is a draw root: "L0#i", "L1#i" or "none".
std::string rootOf(const discovery::Sampler& s,uint64_t H,uint64_t top){
    for(int L=0;L<Layers;++L){const uint64_t a=H+CanvasRoots+LayerStride*uint64_t(L);const auto n=rd<int32_t>(s,a);const auto data=ptrAt(s,a+8);
        if(!n||*n<=0||*n>4096||!data)continue;
        for(int32_t i=0;i<*n;++i){const auto v=rd<uint64_t>(s,*data+8ull*uint64_t(i));if(v&&*v==top)return "L"+std::to_string(L)+"#"+std::to_string(i);}}
    return "none";}
}
Fields elementFields(const discovery::Sampler& s,uint64_t base,uint64_t H,uint64_t el){
    Fields f;auto add=[&](const char* k,const std::string& v){f.emplace_back(k,v);};
    const auto vt=rd<uint64_t>(s,el);
    add("cls",vt?className(base,*vt):std::string("vt=?"));
    const auto res=ptrAt(s,el+ElResource);add("res",res?hex(*res):std::string("0"));add("name","\""+(res?resName(s,*res):std::string())+"\"");
    add("canvas",qwordAt(s,el+ElCanvas));
    // The parent chain: depth, the top's draw-root slot, and whether every ancestor is visible.
    uint64_t top=el;int depth=0;bool chainVisible=true;std::string chain;
    for(auto p=ptrAt(s,el+ElParent);p&&size_t(depth)<MaxHudDepth;p=ptrAt(s,*p+ElParent)){
        ++depth;top=*p;const auto pv=rd<uint8_t>(s,*p+ElVisible),pa=rd<uint8_t>(s,*p+ElAncestorsVisible);
        if(!pv||!pa||!*pv||!*pa)chainVisible=false;
        if(depth<=3){const auto pr=ptrAt(s,*p+ElResource);chain+=(depth>1?">":"")+(pr?resName(s,*pr):std::string("?"))+"("+byteAt(s,*p+ElVisible)+"/"+byteAt(s,*p+ElAncestorsVisible)+")";}}
    add("parent",qwordAt(s,el+ElParent));add("depth",std::to_string(depth));add("chain",chain.empty()?"-":chain);add("chain_visible",chainVisible?"1":"0");
    add("root",rootOf(s,H,top));
    add("kids",ints(s,el+ElChildCount,1));add("list50",ints(s,el+ElListA,1));add("list60",ints(s,el+ElListB,1));
    add("vis",byteAt(s,el+ElVisible));add("anc",byteAt(s,el+ElAncestorsVisible));add("b72",byteAt(s,el+ElFlag72));
    add("color",floats(s,el+ElColor,4));add("opacity",floats(s,el+ElOpacity,1));add("scale",floats(s,el+ElScale,1));
    add("fade",floats(s,el+ElFade,1));add("rate",floats(s,el+ElFadeRate,1));
    const auto a=rd<float>(s,el+ElAlpha),fa=rd<float>(s,el+ElFade),op=rd<float>(s,el+ElOpacity);
    add("drawn_alpha",a&&fa&&op?num(*a**fa**op):std::string("?"));
    add("dirty",byteAt(s,el+ElDirty));add("snap",ints(s,el+ElSnap,1));add("units",ints(s,el+ElUnits,4));
    add("pos",floats(s,el+ElPosition,4));add("size",floats(s,el+ElSize,2));add("xf",floats(s,el+ElTransform,16));
    if(vt&&*vt==base+HudTextVtable){
        add("typeface",qwordAt(s,el+TxTypeface));add("style",qwordAt(s,el+TxStyle));add("font",ints(s,el+TxFontSize,1));
        add("layout",qwordAt(s,el+TxLayout));add("box",floats(s,el+TxBox,2));
        const auto t=uiString(s,el+TextString);add("text",t?qt(*t):std::string("(unreadable)"));}
    return f;}
std::vector<std::string> fieldDiff(const char* a,const Fields& fa,const char* b,const Fields& fb){
    std::vector<std::string> out;
    for(const auto& [k,v]:fa){
        if(k=="text")continue;
        const auto it=std::find_if(fb.begin(),fb.end(),[&](const auto& p){return p.first==k;});
        const std::string w=it==fb.end()?std::string("(none)"):it->second;
#ifndef MUTANT_UIPROBE_FIELDDIFF
        if(w==v)continue;
#endif
        out.push_back("UIPROBE hud fields diff "+k+" "+a+"="+v+" "+b+"="+w);}
    return out;}
uint64_t drawnText(const discovery::Sampler& s,uint64_t base,uint64_t H,const std::vector<uint64_t>& skip){
    std::vector<uint64_t> seen;
    for(int L=0;L<Layers;++L){
        const uint64_t a=H+CanvasRoots+LayerStride*uint64_t(L);const auto n=rd<int32_t>(s,a);const auto data=ptrAt(s,a+8);
        if(!n||*n<=0||*n>4096||!data)continue;
        for(int32_t r=0;r<*n;++r){
            const auto top=ptrAt(s,*data+8ull*uint64_t(r));if(!top)continue;
            std::vector<std::pair<uint64_t,size_t>> stack{{*top,0}};
            while(!stack.empty()&&seen.size()<MaxHudNodes){
                const auto [el,depth]=stack.back();stack.pop_back();
                if(std::find(seen.begin(),seen.end(),el)!=seen.end())continue;
                seen.push_back(el);
                const auto vis=rd<uint8_t>(s,el+ElVisible),anc=rd<uint8_t>(s,el+ElAncestorsVisible);
                if(!vis||!anc||!*vis||!*anc)continue;   // hidden: so is everything under it
                const auto vt=rd<uint64_t>(s,el);
                if(vt&&*vt==base+HudTextVtable&&std::find(skip.begin(),skip.end(),el)==skip.end()){
                    const auto al=rd<float>(s,el+ElAlpha),fa=rd<float>(s,el+ElFade),op=rd<float>(s,el+ElOpacity);const auto t=uiString(s,el+TextString);
                    if(al&&fa&&op&&*al>0&&*fa>0&&*op>0&&t&&!t->empty())return el;}
                const auto k=rd<int32_t>(s,el+ElChildCount);const auto kids=ptrAt(s,el+ElChildren);
                if(!k||*k<=0||*k>4096||!kids||depth+1>MaxHudDepth)continue;
                for(int32_t i=*k-1;i>=0;--i){const auto c=ptrAt(s,*kids+8ull*uint64_t(i));if(c)stack.push_back({*c,depth+1});}}}}
    return 0;}
int childIndex(const discovery::Sampler& s,uint64_t parent,uint64_t el){
    if(!parent||!el)return -1;
    const auto n=rd<int32_t>(s,parent+ElChildCount);const auto kids=ptrAt(s,parent+ElChildren);
    if(!n||*n<=0||*n>4096||!kids)return -1;
    for(int32_t i=0;i<*n;++i){const auto v=rd<uint64_t>(s,*kids+8ull*uint64_t(i));if(v&&*v==el)return i;}
    return -1;}
std::vector<Write> tweakWrites(const Tweak& t){
    std::vector<Write> w;
    auto put=[&](uint64_t at,auto v){std::vector<uint8_t> b(sizeof v);std::memcpy(b.data(),&v,sizeof v);w.push_back({at,b});};
    if(t.key=="vis")put(ElVisible,uint8_t(t.v[0]!=0));
    else if(t.key=="anc")put(ElAncestorsVisible,uint8_t(t.v[0]!=0));
    else if(t.key=="dirty")put(ElDirty,uint8_t(t.v[0]!=0));
    else if(t.key=="alpha")put(ElAlpha,t.v[0]);
    else if(t.key=="opacity")put(ElOpacity,t.v[0]);
    else if(t.key=="fade"){put(ElFade,t.v[0]);
#ifndef MUTANT_UIPROBE_FADERATE
        put(ElFadeRate,0.f);   // or the draw walk moves it on
#endif
    }
    else if(t.key=="snap")put(ElSnap,int32_t(t.v[0]));
    else if(t.key=="units")put(ElUnits,std::array<int32_t,4>{int32_t(t.v[0]),int32_t(t.v[1]),int32_t(t.v[2]),int32_t(t.v[3])});
    return w;}
std::string lockEffect(const discovery::Sampler& s,uint64_t pc){
    auto bits=[&](uint64_t at)->std::string{std::array<uint32_t,InputWords> m{};if(!s.read(at,m.data(),sizeof m))return "?";int n=0;for(auto v:m)for(int k=0;k<32;++k)n+=(v>>k)&1;return std::to_string(n);};
    const auto ia=rd<uint32_t>(s,pc+EffectIntA),ib=rd<uint32_t>(s,pc+EffectIntB);
    return "bitsA="+bits(pc+EffectMaskA)+" intA="+(ia?hex(*ia):std::string("?"))+" bitsB="+bits(pc+EffectMaskB)+" intB="+(ib?hex(*ib):std::string("?"));}

// ---- The dialogue's hooks' shared state ----
std::vector<std::u16string> Dialog::extraRows(uint64_t ds){
    std::lock_guard<std::mutex> g(m_);
    if(rows_.size()<=3||ds_==ds)return {};
    ds_=ds;return std::vector<std::u16string>(rows_.begin()+3,rows_.end());}
bool Dialog::decided(int row){
    std::lock_guard<std::mutex> g(m_);
    if(rows_.empty())return false;
    chosen_=row;out_.push_back("UIPROBE dialog chosen row="+std::to_string(row)+" label="+(row>=0&&size_t(row)<rows_.size()?qt(rows_[size_t(row)]):std::string("(none)")));
    return true;}

// ---- G: the HUD lab ----
namespace {
std::u16string ascii16(const std::string& t){std::u16string u;for(char ch:t)u+=char16_t(static_cast<unsigned char>(ch));return u;}
}
bool Hud::active() const {std::lock_guard<std::mutex> g(m_);return hooked_||lifeUntil_>0||dumpMax_;}
uint64_t Hud::element() const {std::lock_guard<std::mutex> g(m_);return el_;}
uint64_t Hud::clone() const {std::lock_guard<std::mutex> g(m_);return cloneEl_;}
uint64_t Hud::made() const {std::lock_guard<std::mutex> g(m_);return made_;}
std::vector<std::string> Hud::run(const Command& c,const Frame& f){
    std::lock_guard<std::mutex> g(m_);std::vector<std::string> out;auto say=[&](const std::string& l){out.push_back(l);};
    if(!n_){say("UIPROBE hud refused: the game's calls are not bound");return out;}
    std::string why;const auto H=canvas(*f.s,f.base,why);
    if(c.mode==Mode::Read){
        say("UIPROBE hud state hooked="+std::string(hooked_?"1":"0")+" calls="+std::to_string(calls_)+" thread="+std::to_string(thread_)+" hook_canvas="+hex(canvas_)+
            " tick_canvas="+(H?hex(*H):"none why="+why)+" el="+hex(el_)+" layer="+std::to_string(layerIn_)+" made="+std::to_string(made_)+" text="+qt(shownText_));
        return out;}
    if(c.mode==Mode::Watch){lifeUntil_=f.now+c.seconds;lifeCanvas_=H.value_or(0);
        say("UIPROBE hud life start seconds="+num(c.seconds)+" canvas="+hex(lifeCanvas_)+" in_world="+(f.inWorld?"1":"0")+" el="+hex(el_));return out;}
    if((c.mode==Mode::Show||(c.mode==Mode::Clone&&!c.all))&&!f.inWorld){say("UIPROBE hud refused: not in the world");return out;}
    if((c.mode==Mode::Set||c.mode==Mode::Count)&&!wantShown_){say("UIPROBE hud refused: nothing shown (hud show first)");return out;}
    if(!hooked_){
        const std::string w=n_->hudHook?n_->hudHook(this):"no hook call";
        if(!w.empty()){say("UIPROBE hud refused: the HUD update hook: "+w);return out;}
        hooked_=true;callsChanged_=f.now;pollCalls_=calls_;
        say("UIPROBE hud hook in (the info log's pre-update, vtable "+hex(InfoLogVtable)+" +"+hex(PreUpdateSlot)+")");}
    switch(c.mode){
    case Mode::Dump:dumpMax_=c.max;dumpAsked_=f.now;say("UIPROBE hud dump asked max="+std::to_string(c.max)+" (answered from the HUD update; from the game thread after "+num(DumpFallbackSeconds)+" s)");break;
    case Mode::Show:wantShown_=true;wantLayer_=c.layer;wantText_=c.textGiven?c.text:u"OpenStrand test";countSeconds_=0;
        say("UIPROBE hud show asked layer="+std::to_string(c.layer)+" text="+qt(wantText_));break;
    case Mode::Set:wantText_=c.text;countSeconds_=0;say("UIPROBE hud text asked text="+qt(wantText_));break;
    case Mode::Count:countSeconds_=c.seconds;countStart_=-1;say("UIPROBE hud count asked seconds="+num(c.seconds));break;
    case Mode::Off:wantShown_=false;countSeconds_=0;say("UIPROBE hud off asked el="+hex(el_));break;
    case Mode::Fields:fieldsAsked_=true;fieldsAt_=c.address;say("UIPROBE hud fields asked ours="+hex(el_)+" clone="+hex(cloneEl_)+" stock="+(c.address?hex(c.address):std::string("(first drawn HUDText)")));break;
    case Mode::Tune:{std::string l="UIPROBE hud set asked target="+std::string(c.clone?"clone":"ours");
        for(const auto& t:c.tweaks){tweaks_.push_back({c.clone,t});l+=" "+t.key+"=";for(int i=0;i<t.n;++i)l+=(i?",":"")+num(t.v[size_t(i)]);}
        say(l);break;}
    case Mode::Boxed:setBoxedText(c.all);say(std::string("UIPROBE hud boxed ")+(c.all?"on":"off")+" (the next element made "+(c.all?"sits in a layer of our own":"is a bare parentless text")+")");break;
    case Mode::Clone:
        if(c.all){wantClone_=false;say("UIPROBE hud clone off asked el="+hex(cloneEl_));break;}
        if(wantClone_&&cloneParentKind_!=c.parent){say("UIPROBE hud clone refused: one is under the "+std::string(cloneParentKind_?"info log":"root")+" (clone off first)");break;}
        wantClone_=true;cloneParentKind_=c.parent;cloneText_=c.textGiven?c.text:u"OpenStrand clone";
        say("UIPROBE hud clone asked parent="+std::string(c.parent?"infolog":"root")+" text="+qt(cloneText_));break;
    default:break;}
    return out;}
std::vector<std::string> Hud::poll(const Frame& f){
    std::lock_guard<std::mutex> g(m_);std::vector<std::string> out=std::move(out_);out_.clear();
    if(dumpMax_&&f.now-dumpAsked_>=DumpFallbackSeconds){
        std::string why;const auto H=canvas(*f.s,f.base,why);
        if(H)for(auto& l:hudTree(*f.s,f.base,*H,dumpMax_,"tick"))out.push_back(l);
        else out.push_back("UIPROBE hud dump: no canvas from the game thread either ("+why+")");
        dumpMax_=0;}
    if(hooked_){
        if(calls_!=pollCalls_){if(idle_)out.push_back("UIPROBE hud hook running again t="+num(f.now)+" calls="+std::to_string(calls_));idle_=false;pollCalls_=calls_;callsChanged_=f.now;}
        else if(!idle_&&f.now-callsChanged_>=HookIdleSeconds){idle_=true;out.push_back("UIPROBE hud hook idle t="+num(f.now)+" (no HUD update for "+num(HookIdleSeconds)+" s) calls="+std::to_string(calls_));}}
    if(lifeUntil_>0){
        if(f.now>=lifeUntil_){lifeUntil_=0;out.push_back("UIPROBE hud life end canvas="+hex(lifeCanvas_)+" el="+hex(el_)+" made="+std::to_string(made_));}
        else{std::string why;const uint64_t H=canvas(*f.s,f.base,why).value_or(0);
            if(H!=lifeCanvas_){out.push_back("UIPROBE hud life t="+num(f.now)+" canvas old="+hex(lifeCanvas_)+" new="+hex(H)+" in_world="+(f.inWorld?"1":"0")+" hook_canvas="+hex(canvas_)+
                " el="+hex(el_)+(H?"":" why="+why));lifeCanvas_=H;}}}
    return out;}
void Hud::hook(const discovery::Sampler& s,uint64_t base,uint64_t logic,double now,uint32_t thread){
    std::lock_guard<std::mutex> g(m_);hookLocked(s,base,logic,now,thread);}
void Hud::hookLocked(const discovery::Sampler& s,uint64_t base,uint64_t logic,double now,uint32_t thread){
    ++calls_;
    if(!thread_){thread_=thread;out_.push_back("UIPROBE hud hook first call thread="+std::to_string(thread)+" logic="+hex(logic));}
    else if(thread!=thread_&&threadChanges_<8){++threadChanges_;out_.push_back("UIPROBE hud hook thread changed from="+std::to_string(thread_)+" to="+std::to_string(thread));thread_=thread;}
    const auto H=ptrAt(s,logic+LogicCanvas);if(!H)return;
    if(*H!=canvas_){
#ifndef MUTANT_UIPROBE_CANVAS
        if(canvas_)out_.push_back("UIPROBE hud canvas changed old="+hex(canvas_)+" new="+hex(*H)+" dropped_el="+hex(el_)+" (not touched)");
        el_=0;layerIn_=-1;shownText_.clear();
        if(cloneEl_)out_.push_back("UIPROBE hud canvas changed: clone el="+hex(cloneEl_)+" dropped (not touched)");
        cloneEl_=0;cloneParent_=0;cloneShown_.clear();
#endif
        canvas_=*H;}
    if(el_&&!rootListed(s,canvas_,layerIn_,el_)){out_.push_back("UIPROBE hud element gone el="+hex(el_)+" (not in its draw-root list; dropped, not touched)");el_=0;layerIn_=-1;shownText_.clear();}
    if(cloneEl_&&childIndex(s,cloneParent_,cloneEl_)<0){out_.push_back("UIPROBE hud clone gone el="+hex(cloneEl_)+" (not a child of "+hex(cloneParent_)+" any more; dropped, not touched)");cloneEl_=0;cloneParent_=0;cloneShown_.clear();}
    if(dumpMax_){for(auto& l:hudTree(s,base,canvas_,dumpMax_,"hook"))out_.push_back(l);dumpMax_=0;}
    ownLocked(s,base,logic,now);
    cloneLocked(s,base,logic);
    tweakLocked(s,base);
    if(fieldsAsked_){fieldsAsked_=false;
        const uint64_t stock=fieldsAt_?fieldsAt_:drawnText(s,base,canvas_,{el_,cloneEl_});
        auto line=[&](const char* who,uint64_t el)->Fields{
            if(!el){out_.push_back(std::string("UIPROBE hud fields who=")+who+" none");return {};}
            const Fields f=elementFields(s,base,canvas_,el);std::string l=std::string("UIPROBE hud fields who=")+who+" at="+hex(el);
            for(const auto& [k,v]:f)l+=" "+k+"="+v;
            out_.push_back(l);return f;};
        if(el_&&textOf(s,el_)!=el_)line("root",el_);
        const Fields o=line("ours",el_?textOf(s,el_):0),c=line("clone",cloneEl_),k=line("stock",stock);
        if(!o.empty()&&!k.empty())for(auto& l:fieldDiff("ours",o,"stock",k))out_.push_back(l);
        if(!c.empty()&&!k.empty())for(auto& l:fieldDiff("clone",c,"stock",k))out_.push_back(l);
        out_.push_back("UIPROBE hud fields end");}}
uint64_t Hud::stockLocked(const discovery::Sampler& s,uint64_t base,uint64_t logic,const char* verb){
    const auto res=ptrAt(s,logic+LogicResource);const uint64_t stock=res?ptrAt(s,*res+InfoLogTextElement).value_or(0):0;
#ifndef MUTANT_UIPROBE_STOCK
    const auto vt=stock?rd<uint64_t>(s,stock):std::nullopt;
    if(!vt||*vt!=base+TextResVtable){out_.push_back(std::string("UIPROBE hud ")+verb+" refused: the info log's TextElements ("+hex(stock)+") is not a HUDTextResource");return 0;}
#else
    (void)base;
#endif
    return stock;}
void Hud::ownLocked(const discovery::Sampler& s,uint64_t base,uint64_t logic,double now){
    if(!wantShown_){
        if(el_){n_->showElement(el_,false,0.f);
#ifndef MUTANT_UIPROBE_HUDREMOVE
            n_->removeRoot(canvas_,layerIn_,el_);
#endif
            out_.push_back("UIPROBE hud hidden el="+hex(el_)+" layer="+std::to_string(layerIn_)+" listed="+(rootListed(s,canvas_,layerIn_,el_)?"1":"0"));
            el_=0;layerIn_=-1;shownText_.clear();}
        return;}
    if(!el_){
        if(made_>=MaxHudElements){if(!madeRefusal_)out_.push_back("UIPROBE hud show refused: "+std::to_string(MaxHudElements)+" elements made in this process");madeRefusal_=true;wantShown_=false;return;}
        const uint64_t stock=stockLocked(s,base,logic,"show");if(!stock){wantShown_=false;return;}
        const int32_t font=rd<int32_t>(s,stock+TrFontSize).value_or(0);
        const uint64_t el=n_->makeText(canvas_,stock,textResourceWrites(font));++made_;
        if(!el){out_.push_back("UIPROBE hud show refused: the factory made no element");wantShown_=false;return;}
        n_->addRoot(canvas_,wantLayer_,el);el_=el;layerIn_=wantLayer_;shownText_.clear();
        // A draw root's fade (+0xa8) is constructed 0 and the root path never sets it (ui1: made, listed, never drawn); a
        // show sets it only when +0x70 changes, and +0x70 is constructed 1. So hide, then show: fade 1, no fade-in.
#ifndef MUTANT_UIPROBE_FADE
        n_->showElement(el,false,0.f);
#endif
        n_->showElement(el,true,0.f);
        out_.push_back("UIPROBE hud created el="+hex(el)+" canvas="+hex(canvas_)+" layer="+std::to_string(layerIn_)+" stock="+hex(stock)+" font="+std::to_string(font)+
            " listed="+(rootListed(s,canvas_,layerIn_,el)?"1":"0")+" made="+std::to_string(made_)+" vis="+byteAt(s,el+ElVisible)+"/"+byteAt(s,el+ElAncestorsVisible)+
            " fade="+floats(s,el+ElFade,1)+" opacity="+floats(s,el+ElOpacity,1)+" alpha="+floats(s,el+ElAlpha,1));}
    if(layerIn_!=wantLayer_){n_->removeRoot(canvas_,layerIn_,el_);n_->addRoot(canvas_,wantLayer_,el_);
        out_.push_back("UIPROBE hud moved el="+hex(el_)+" from="+std::to_string(layerIn_)+" to="+std::to_string(wantLayer_));layerIn_=wantLayer_;}
    std::u16string t=wantText_;bool counting=false;
    if(countSeconds_>0){if(countStart_<0)countStart_=now;const double k=now-countStart_;
        if(k<=countSeconds_){t=u"OpenStrand test "+ascii16(std::to_string(int(k)));counting=true;}
        else{countSeconds_=0;out_.push_back("UIPROBE hud count end");t=shownText_;}}
    if(t!=shownText_){const uint64_t te=textOf(s,el_);n_->setText(te,t);shownText_=t;const auto back=uiString(s,te+TextString);
        out_.push_back(std::string(counting?"UIPROBE hud count":"UIPROBE hud text set")+" el="+hex(el_)+" text="+qt(t)+" now="+(back?qt(*back):std::string("(unreadable)")));}}
void Hud::cloneLocked(const discovery::Sampler& s,uint64_t base,uint64_t logic){
    if(!wantClone_){
        if(cloneEl_){const int i=childIndex(s,cloneParent_,cloneEl_);n_->showElement(cloneEl_,false,0.f);
#ifndef MUTANT_UIPROBE_CLONE_REMOVE
            if(i>=0)n_->removeChild(cloneParent_,i);
#endif
            out_.push_back("UIPROBE hud clone removed el="+hex(cloneEl_)+" parent="+hex(cloneParent_)+" index="+std::to_string(i)+" still_child="+(childIndex(s,cloneParent_,cloneEl_)>=0?"1":"0"));
            cloneEl_=0;cloneParent_=0;cloneShown_.clear();}
        return;}
    if(!cloneEl_){
        if(made_>=MaxHudElements){out_.push_back("UIPROBE hud clone refused: "+std::to_string(MaxHudElements)+" elements made in this process");wantClone_=false;return;}
        uint64_t parent=0;
        if(cloneParentKind_==0){const auto data=ptrAt(s,canvas_+CanvasRoots+8);const auto n=rd<int32_t>(s,canvas_+CanvasRoots);
            if(data&&n&&*n>0)parent=ptrAt(s,*data).value_or(0);}
        else{const auto slot=ptrAt(s,logic+InfoLogSlot0);parent=slot?ptrAt(s,*slot+ElParent).value_or(0):0;}
        if(!parent){out_.push_back(std::string("UIPROBE hud clone refused: no parent (")+(cloneParentKind_?"the info log's first line slot has none":"no layer-0 draw root")+")");wantClone_=false;return;}
        const uint64_t stock=stockLocked(s,base,logic,"clone");if(!stock){wantClone_=false;return;}
        const uint64_t el=n_->cloneElement(parent,stock);++made_;
        if(!el){out_.push_back("UIPROBE hud clone refused: the factory made no element");wantClone_=false;return;}
        n_->showElement(el,true,0.f);
        cloneEl_=el;cloneParent_=parent;cloneShown_.clear();
        const auto pr=ptrAt(s,parent+ElResource);
        out_.push_back("UIPROBE hud clone made el="+hex(el)+" parent="+hex(parent)+" parent_name=\""+(pr?resName(s,*pr):std::string())+"\" index="+std::to_string(childIndex(s,parent,el))+
            " made="+std::to_string(made_)+" vis="+byteAt(s,el+ElVisible)+"/"+byteAt(s,el+ElAncestorsVisible)+" fade="+floats(s,el+ElFade,1)+" rate="+floats(s,el+ElFadeRate,1)+
            " pos="+floats(s,el+ElPosition,2)+" size="+floats(s,el+ElSize,2));}
    if(cloneText_!=cloneShown_){n_->setText(cloneEl_,cloneText_);cloneShown_=cloneText_;const auto back=uiString(s,cloneEl_+TextString);
        out_.push_back("UIPROBE hud clone text set el="+hex(cloneEl_)+" text="+qt(cloneText_)+" now="+(back?qt(*back):std::string("(unreadable)")));}}
void Hud::tweakLocked(const discovery::Sampler& s,uint64_t base){
    (void)base;
    for(const auto& [clone,t]:tweaks_){
        const uint64_t el=clone?cloneEl_:(el_?textOf(s,el_):0);const char* who=clone?"clone":"ours";
        if(!el){out_.push_back(std::string("UIPROBE hud set refused: no element (")+who+") for "+t.key);continue;}
        if(t.key=="pos")n_->setPosition(el,t.v[0],t.v[1]);
        else if(t.key=="size")n_->setSize(el,t.v[0],t.v[1]);
        else if(t.key=="show")n_->showElement(el,t.v[0]!=0,0.f);
        else for(const auto& w:tweakWrites(t))n_->writeBytes(el+w.offset,w.bytes);
        out_.push_back(std::string("UIPROBE hud set ")+who+" el="+hex(el)+" "+t.key+" now: pos="+floats(s,el+ElPosition,2)+" size="+floats(s,el+ElSize,2)+
            " vis="+byteAt(s,el+ElVisible)+"/"+byteAt(s,el+ElAncestorsVisible)+" alpha="+floats(s,el+ElAlpha,1)+" fade="+floats(s,el+ElFade,1)+" opacity="+floats(s,el+ElOpacity,1)+
            " dirty="+byteAt(s,el+ElDirty)+" snap="+ints(s,el+ElSnap,1)+" units="+ints(s,el+ElUnits,4)+
            " parent="+qwordAt(s,el+ElParent)+" xf="+floats(s,el+ElTransform+0x30,3)+" (the transform's translation is read after the next draw)");}
    tweaks_.clear();}

void Scan::start(std::vector<Region> regions,uint64_t target){
    regions_.clear();total_=0;
    for(const auto& r:regions){if(!r.size||r.start%8)continue;if(total_+r.size>ScanTotalCap)break;regions_.push_back(r);total_+=r.size;}
    region_=0;offset_=0;target_=target;scanned_=0;unreadable_=0;hits_.clear();running_=!regions_.empty();}
bool Scan::step(const discovery::Sampler& s,uint64_t budget){
    if(!running_)return false;
    uint64_t done=0;
    while(done<budget&&region_<regions_.size()){
        const auto& r=regions_[region_];
        const uint64_t n=std::min<uint64_t>({ScanChunk,r.size-offset_,budget-done});
        if(n<8){region_++;offset_=0;continue;}
        buffer_.resize(size_t(n));
        if(s.readOnce(r.start+offset_,buffer_.data(),size_t(n))){
#ifndef MUTANT_UIPROBE_SCAN_ALIGN
            for(uint64_t k=0;k+8<=n;k+=8){
#else
            for(uint64_t k=0;k+16<=n;k+=8){
#endif
                uint64_t v;std::memcpy(&v,buffer_.data()+k,8);
                if(v==target_&&hits_.size()<MaxHits)hits_.push_back(r.start+offset_+k);}}
        else unreadable_+=n;
        scanned_+=n;done+=n;offset_+=n;
        if(offset_>=r.size){++region_;offset_=0;}}
    if(region_>=regions_.size())running_=false;
    return running_;}

// ---- The Lab ----
uint64_t Lab::hub(const Frame& f) const {const auto h=ptrAt(*f.s,f.base+HubGlobal);return h?*h:0;}
std::vector<std::string> Lab::stopTimer(const Frame& f,const char* why){
    std::vector<std::string> out;if(!timer_.entry)return out;
    const bool listed=timerListed(*f.s,timer_.T,timer_.entry);
    if(listed){n_.timerShow(timer_.entry,false);n_.timerRemove(timer_.entry);}
    out.push_back(std::string("UIPROBE timer stopped why=")+why+" entry="+hex(timer_.entry)+(listed?" removed=1":" removed=0 (no longer in the lists: not touched)"));
    timer_=Timer{};return out;}
std::vector<std::string> Lab::run(const Command& c,const Frame& f){
    std::vector<std::string> out;auto say=[&](const std::string& l){out.push_back(l);};
    if(!bound_){say("UIPROBE refused: the game's calls are not bound");return out;}
    const uint64_t U=hub(f);
    auto needWorld=[&](const char* verb)->bool{
        if(!f.inWorld){say(std::string("UIPROBE ")+verb+" refused: not in the world");return false;}
        if(!U){say(std::string("UIPROBE ")+verb+" refused: no UI hub");return false;}
        return true;};
    auto obj=[&](uint64_t off){const auto v=U?ptrAt(*f.s,U+off):std::nullopt;return v.value_or(0);};
    switch(c.verb){
    case Verb::State:{
        say("UIPROBE state hub="+hex(U)+" infolog="+hex(obj(HubInfoLog))+" tracker_data="+hex(obj(HubTracker))+" timer="+hex(obj(HubTimer))+" telop="+hex(obj(HubTelop))+
            " guide="+hex(obj(HubGuide))+" subtitles="+hex(obj(HubSubtitles))+" orders="+hex(obj(HubOrders))+" input="+hex(obj(HubInput)));
        if(U){const auto fl=rd<uint32_t>(*f.s,U+HubSubtitleFlags);const auto busy=rd<int32_t>(*f.s,U+HubSubtitleBusy);const auto tb=obj(HubTelop)?rd<uint64_t>(*f.s,obj(HubTelop)+TelopBusy):std::nullopt;
            say("UIPROBE state subtitle_flags="+(fl?hex(*fl):std::string("?"))+" subtitle_bit6="+(fl?std::to_string((*fl&SubtitleBit)?1:0):std::string("?"))+
                " subtitle_420="+(busy?std::to_string(*busy):std::string("?"))+" telop_busy="+(tb?hex(*tb):std::string("?"))+" in_world="+(f.inWorld?"1":"0"));}
        std::string why;const auto L=hudLogic(*f.s,f.base,TrackerVtable,why);
        say("UIPROBE state tracker_logic="+(L?hex(*L):"none why="+why));
        if(const auto T=obj(HubTimer)){std::string l="UIPROBE state timer_lists";for(auto off:TimerLists)l+=" +"+hex(off).substr(2)+"="+std::to_string(rd<int32_t>(*f.s,T+off).value_or(-1));say(l);}
        return out;}
    case Verb::Caption:{
        if(c.mode==Mode::Off){if(!needWorld("caption"))return out;n_.captionHide();say("UIPROBE caption hidden");return out;}
        if(!needWorld("caption"))return out;
        const std::u16string body=c.textGiven?c.text:u"A <color name=red>B</color> <color name=green>C</color><br>D";
        say(std::string("UIPROBE caption ")+(n_.caption(u"UIPROBE",body)?"shown":"refused: no telop HUD now")+" text="+qt(body));
        return out;}
    case Verb::Info:{
        if(!needWorld("info"))return out;
        std::vector<uint32_t> colours;if(c.mode==Mode::All)colours={0,1,2,3,4};else colours={c.colour};
        for(auto k:colours){
            std::u16string t=c.textGiven?c.text:u"UIPROBE colour ";if(!c.textGiven)for(char ch:std::to_string(k))t+=char16_t(ch);
            else if(c.mode==Mode::All){t=u"["+std::u16string(1,char16_t('0'+k))+u"] "+c.text;}
            say("UIPROBE info colour="+std::to_string(k)+(n_.info(t,uint8_t(k))?" queued":" refused: no info-log HUD now")+" text="+qt(t));}
        return out;}
    case Verb::Timer:{
        if(c.mode==Mode::Dump){
            const auto T=obj(HubTimer);say("UIPROBE timer dump T="+hex(T)+" mine="+hex(timer_.entry)+" listed="+(T&&timer_.entry&&timerListed(*f.s,T,timer_.entry)?"1":"0"));
            if(T)for(auto off:TimerLists){const auto n=rd<int32_t>(*f.s,T+off);const auto a=ptrAt(*f.s,T+off+8);
                std::string l="UIPROBE timer list +"+hex(off).substr(2)+" n="+std::to_string(n.value_or(-1));
                if(n&&a&&*n>0&&uint32_t(*n)<=MaxTimerList)for(int32_t i=0;i<*n;++i){const auto e=ptrAt(*f.s,*a+8ull*uint64_t(i));if(!e)continue;
                    const auto kind=rd<uint8_t>(*f.s,*e+EntryKind);const auto left=rd<float>(*f.s,*e+EntryLeft);const auto tot=rd<float>(*f.s,*e+EntryTotal);const auto sh=rd<uint8_t>(*f.s,*e+EntryShown);
                    const auto txt=uiString(*f.s,*e+8);
                    l+=" ["+hex(*e)+" kind="+std::to_string(kind.value_or(255))+" left="+num(left.value_or(-1))+" total="+num(tot.value_or(-1))+" shown="+std::to_string(sh.value_or(255))+
                       " text="+(txt?qt(*txt):std::string("?"))+"]";}
                say(l);}
            return out;}
        if(c.mode==Mode::Off){if(!timer_.entry){say("UIPROBE timer off: none");return out;}for(auto& l:stopTimer(f,"asked off"))say(l);return out;}
        if(!needWorld("timer"))return out;
        if(timer_.entry){say("UIPROBE timer refused: one is running ("+hex(timer_.entry)+"); timer off first");return out;}
        if(timersMade_>=MaxTimers){say("UIPROBE timer refused: "+std::to_string(MaxTimers)+" entries made in this process (each kept alive)");return out;}
        const auto T=obj(HubTimer);if(!T){say("UIPROBE timer refused: no TimerHUD data object (hub+0x70)");return out;}
        const uint64_t e=n_.timerAdd(T,c.kind);
        if(!e){say("UIPROBE timer refused: the allocator gave no entry");return out;}
        ++timersMade_;
#ifndef MUTANT_UIPROBE_TIMER_HOLD
        n_.timerHold(e);   // the list's reference is the only one: removing it would free the entry under the HUD
#endif
        n_.writeF32(e+EntryTotal,float(c.seconds));n_.writeF32(e+EntryLeft,float(c.seconds));
        const std::u16string text=c.textGiven?c.text:u"Finish early: 1/3";
        n_.timerText(e,text);n_.timerShow(e,true);
        timer_={T,e,f.world,f.now+c.seconds,c.seconds};
        say("UIPROBE timer shown entry="+hex(e)+" kind="+std::to_string(c.kind)+" seconds="+num(c.seconds)+" listed="+(timerListed(*f.s,T,e)?"1":"0")+" text="+qt(text));
        return out;}
    case Verb::Guide:{
        if(c.mode==Mode::Dump){
            const auto G=obj(HubGuide);uint64_t cur=0;const bool curKnown=G&&f.s->read(G+GuideCurrent,&cur,8);
            const auto shown=G?rd<uint8_t>(*f.s,G+GuideShownFlag):std::nullopt;const auto hide=G?rd<uint8_t>(*f.s,G+GuideHideAsked):std::nullopt;
            say("UIPROBE guide dump data="+hex(G)+" current="+(curKnown?hex(cur):"?")+" mine="+(guides_.empty()?std::string("none"):hex(guides_.back()))+
                " current_is_mine="+(curKnown&&!guides_.empty()&&cur==guides_.back()?"1":"0")+" shown_flag="+(shown?std::to_string(*shown):"?")+
                " hide_asked="+(hide?std::to_string(*hide):"?")+" device="+(f.device?std::to_string(*f.device):std::string("unknown")));
            return out;}
        if(c.mode==Mode::Off){if(guides_.empty()){say("UIPROBE guide off: none");return out;}if(!needWorld("guide"))return out;
            n_.guideHide(guides_.back());say("UIPROBE guide hide asked group="+hex(guides_.back()));return out;}
        if(!needWorld("guide"))return out;
        if(guides_.size()>=MaxGuides){say("UIPROBE guide refused: "+std::to_string(MaxGuides)+" groups made in this process (never freed)");return out;}
        GuideSpec g;g.function=c.function;g.style=c.style;g.seconds=float(c.seconds);g.text=utf8(c.textGiven?c.text:u"UIPROBE agree to finish early");
        const uint64_t at=n_.allocate(BytesAt+g.text.size());
        if(!at||at%16){say("UIPROBE guide refused: no memory for the resources");return out;}
        const auto image=guideImage(at,f.base,g);
        if(image.empty()||!n_.writeBytes(at,image)){say("UIPROBE guide refused: the resources were not written");return out;}
        guides_.push_back(at+GroupAt);n_.guideShow(at+GroupAt);
        say("UIPROBE guide shown group="+hex(at+GroupAt)+" item="+hex(at+ItemAt)+" text_res="+hex(at+TextAt)+" function="+hex(c.function)+" style="+std::to_string(c.style)+
            " seconds="+num(c.seconds)+" device="+(f.device?std::to_string(*f.device):std::string("unknown"))+" text=\""+g.text+"\"");
        return out;}
    case Verb::Tracker:{
        std::string why;const auto L=hudLogic(*f.s,f.base,TrackerVtable,why);
        if(!L){say("UIPROBE tracker refused: "+why);return out;}
        if(c.mode==Mode::Read||c.mode==Mode::Watch){
            int32_t st=-1;const auto lines=trackerLines(*f.s,f.base,*L,st);
            say("UIPROBE tracker logic="+hex(*L)+" state="+std::to_string(st));
            for(const auto& t:lines)say("UIPROBE tracker line "+t.where+" el="+hex(t.element)+" text=\""+t.text+"\"");
            if(c.mode==Mode::Watch){trackerUntil_=f.now+c.seconds;trackerLast_.clear();for(const auto& t:lines)trackerLast_.push_back(t.where+"="+t.text);trackerLast_.push_back("state="+std::to_string(st));
                say("UIPROBE tracker watching seconds="+num(c.seconds));}
            return out;}
        if(!needWorld("tracker"))return out;
        for(bool bg:{false,true}){
            const uint64_t slot=todoElement(*L,c.mission,c.todo,bg);const auto el=ptrAt(*f.s,slot);
#ifndef MUTANT_UIPROBE_TRACKER_VTABLE
            const auto v=el?rd<uint64_t>(*f.s,*el):std::nullopt;
            if(!el||!v||*v!=f.base+HudTextVtable){say(std::string("UIPROBE tracker set refused: ")+(bg?"background":"text")+" element at "+hex(slot)+" is not a HUDText");return out;}
#else
            if(!el){say("UIPROBE tracker set refused: no element");return out;}
#endif
        }
        for(bool bg:{false,true}){const auto el=*ptrAt(*f.s,todoElement(*L,c.mission,c.todo,bg));n_.setText(el,c.text);
            const auto back=uiString(*f.s,el+TextString);
            say(std::string("UIPROBE tracker set m")+std::to_string(c.mission)+".t"+std::to_string(c.todo)+(bg?"_bg":"")+" el="+hex(el)+" now="+(back?qt(*back):std::string("(unreadable)")));}
        return out;}
    case Verb::Ds:{
        if(c.mode==Mode::Find){
            if(scan_.running()){say("UIPROBE ds refused: a scan is running");return out;}
            auto regions=n_.regions();uint64_t total=0;for(const auto& r:regions)total+=r.size;
            scan_.start(std::move(regions),f.base+c.address);ds_=0;
            say("UIPROBE ds scan started vtable="+hex(c.address)+" regions="+std::to_string(total>>20)+"MB to_read="+std::to_string(scan_.total()>>20)+"MB");
            return out;}
        const uint64_t at=c.address?c.address:ds_;
        if(!at){say("UIPROBE ds refused: no data source found yet (ds find)");return out;}
        if(!looksLikeDataSource(*f.s,at))say("UIPROBE ds warning: "+hex(at)+" does not check as a DataSource (dumped anyway)");
        for(auto& l:dumpTree(*f.s,at,c.max))say(l);
        return out;}
    case Verb::Subtitle:{
        if(!needWorld("subtitle"))return out;
        const auto fl=rd<uint32_t>(*f.s,U+HubSubtitleFlags);const auto busy=rd<int32_t>(*f.s,U+HubSubtitleBusy);
        const std::u16string text=c.textGiven?c.text:u"UIPROBE subtitle test";
        n_.subtitle(text,float(c.seconds));
        say("UIPROBE subtitle called seconds="+num(c.seconds)+" bit6="+(fl?std::to_string((*fl&SubtitleBit)?1:0):std::string("?"))+" busy_420="+(busy?std::to_string(*busy):std::string("?"))+
            " path="+(fl&&busy?((*fl&SubtitleBit)&&*busy==0?"direct":"queued"):"unknown")+" text="+qt(text));
        return out;}
    case Verb::Input:{
        if(c.mode==Mode::Off){inputUntil_=0;inputLast_.reset();say("UIPROBE input off");return out;}
        const auto snap=readInput(f);if(!snap){say("UIPROBE input refused: no input snapshot (hub+0x340) or its bitsets do not read");return out;}
        inputUntil_=f.now+c.seconds;inputLast_=snap->held;inputHoldNext_=f.now;
        input2Last_.reset();if(snap->at2)input2Last_=snap->held2;anyLast_=snap->anyNow*2+snap->any;
        say("UIPROBE input start seconds="+num(c.seconds)+" at="+hex(snap->at)+" in_world="+(f.inWorld?"1":"0")+" device="+(f.device?std::to_string(*f.device):std::string("unknown"))+
            " held="+bitList(diffBits({},snap->held).on)+" pressed="+bitList(diffBits({},snap->pressed).on)+" released="+bitList(diffBits({},snap->released).on)+
            " any_now="+std::to_string(snap->anyNow)+" any="+std::to_string(snap->any)+" second="+(snap->at2?hex(snap->at2)+" second_held="+bitList(diffBits({},snap->held2).on):std::string("none")));
        return out;}
    case Verb::Hud:return hud_.run(c,f);
    case Verb::Pause:say("UIPROBE pause "+pauseState(*f.s,f.base)+" busy="+(U?(n_.busy()?"1":"0"):"?"));return out;
    case Verb::PauseMenu:{
        if(!needWorld("pausemenu"))return out;
        const bool busy=n_.busy();const auto before=rd<uint64_t>(*f.s,U+HubMenuPending).value_or(0),cur=rd<uint64_t>(*f.s,U+HubMenuCurrent).value_or(0);
        const auto info=ptrAt(*f.s,U+HubPauseInfo);if(!info){say("UIPROBE pausemenu refused: no pause menu info (hub+0x2a0)");return out;}
        n_.pauseMenu();
        const auto after=rd<uint64_t>(*f.s,U+HubMenuPending).value_or(0);
        say("UIPROBE pausemenu busy_before="+std::string(busy?"1":"0")+" current="+hex(cur)+" pending_before="+hex(before)+" pending_after="+hex(after)+" info="+hex(*info)+
            " result="+(after==*info&&before!=*info?"opened":"refused"));
        return out;}
    case Verb::Dialog:{
        const uint64_t dlg=U?ptrAt(*f.s,U+HubDialog).value_or(0):0;
        if(c.mode==Mode::Read){say("UIPROBE dialog read ours="+std::string(dialogUp_?"1":"0")+" chosen="+std::to_string(dialog_.chosen())+" "+pauseState(*f.s,f.base));return out;}
        if(c.mode==Mode::Off){
            if(!dialogUp_){say("UIPROBE dialog close: none of the probe's");return out;}
            const auto up=dlg?rd<uint8_t>(*f.s,dlg+DlgUp):std::nullopt;
            if(dlg&&up&&*up){n_.writeU8(dlg+DlgUp,0);n_.quitMenu();say("UIPROBE dialog close asked (menu quit)");}
            else say("UIPROBE dialog close: it is no longer up");
            return out;}
        if(!needWorld("dialog"))return out;
        if(dialogUp_){say("UIPROBE dialog refused: the probe's is up (dialog close first)");return out;}
        if(!dlg){say("UIPROBE dialog refused: no dialogue object (hub+0x2c0)");return out;}
        if(n_.busy()){say("UIPROBE dialog refused: the game's UI is busy (0x3007d70)");return out;}
        std::vector<std::u16string> rows;for(uint32_t i=1;i<=c.rows;++i)rows.push_back(u"Row "+ascii16(std::to_string(i)));
        const std::u16string body=c.textGiven?c.text:u"UIPROBE dialog: pick a row";
        const std::string why=n_.dialogOpen(&dialog_,rows,body,c.pause);
        if(!why.empty()){say("UIPROBE dialog refused: "+why);dialog_.clear();return out;}
        dialogUp_=true;dialogSeen_=false;dialogSince_=f.now;pauseLast_=pauseState(*f.s,f.base);
        say("UIPROBE dialog opened pause="+std::string(c.pause?"1":"0")+" rows="+std::to_string(c.rows)+" dialogue="+hex(dlg)+" "+pauseLast_);
        return out;}
    case Verb::Lock:{
        if(c.mode==Mode::Off){if(!lock_){say("UIPROBE lock off: none");return out;}for(auto& l:unlock("asked off"))say(l);return out;}
        if(!needWorld("lock"))return out;
        if(lock_){say("UIPROBE lock refused: one is on (lock off first)");return out;}
        std::string why;const auto pc=controller(*f.s,f.base,why);if(!pc){say("UIPROBE lock refused: "+why);return out;}
        const std::string before=lockEffect(*f.s,*pc);
        if(!c.control)n_.lock(*pc,LockId,c.all,lockMask(c.all));
        lock_=Lock{*pc,f.world,f.now+c.seconds,f.now,c.all,c.control};
        say("UIPROBE lock on mode="+std::string(c.control?"none":c.all?"all":"dpad")+" pc="+hex(*pc)+" seconds="+num(c.seconds)+" table="+lockTable(*f.s,*pc)+
            " effect_before="+before+" effect="+lockEffect(*f.s,*pc));
        return out;}
    case Verb::Bridge:{
        const uint64_t top=U?ptrAt(*f.s,U+HubTopMenu).value_or(0):0;const auto v=top?rd<uint8_t>(*f.s,top+TopMenuBridge):std::nullopt;
        const std::string now="top="+(top?hex(top):std::string("none"))+" status="+(v?std::to_string(*v):std::string("?"))+" menu_current="+hex(U?rd<uint64_t>(*f.s,U+HubMenuCurrent).value_or(0):0);
        if(c.mode==Mode::Read){say("UIPROBE bridge read on="+std::string(bridgeOn_?"1":"0")+" "+now);return out;}
        if(c.mode==Mode::Show){bridgeOn_=true;bridgeLast_=-1;say("UIPROBE bridge on "+now);return out;}
        if(!bridgeOn_){say("UIPROBE bridge off: it was not on");return out;}
        bridgeOn_=false;bridgeLast_=-1;
#ifndef MUTANT_UIPROBE_BRIDGE_RESTORE
        if(bridgeSaved_&&top)say(std::string("UIPROBE bridge off restored=")+std::to_string(*bridgeSaved_)+(n_.writeU8(top+TopMenuBridge,*bridgeSaved_)?"":" (write refused)"));
        else
#endif
        say("UIPROBE bridge off (nothing was forced)");
        bridgeSaved_.reset();return out;}
    }
    return out;}

std::optional<Lab::InputSnap> Lab::readInput(const Frame& f) const {
    const uint64_t U=hub(f);const auto I=U?ptrAt(*f.s,U+HubInput):std::nullopt;if(!I)return std::nullopt;
    InputSnap n;n.at=*I;
    if(!f.s->read(*I+InputHeld,n.held.data(),sizeof n.held)||!f.s->read(*I+InputPressed,n.pressed.data(),sizeof n.pressed)||!f.s->read(*I+InputReleased,n.released.data(),sizeof n.released))return std::nullopt;
    if(const auto a=rd<uint8_t>(*f.s,*I+InputAnyNow))n.anyNow=*a;
    if(const auto a=rd<uint8_t>(*f.s,*I+InputAny))n.any=*a;
    if(const auto I2=ptrAt(*f.s,U+HubInput2);I2&&f.s->read(*I2+InputHeld,n.held2.data(),sizeof n.held2))n.at2=*I2;
    return n;}
std::vector<std::string> Lab::endDialog(const char* why){
    std::vector<std::string> out=dialog_.drain();
    n_.dialogRestore();
    out.push_back(std::string("UIPROBE dialog closed why=")+why+" chosen="+std::to_string(dialog_.chosen())+" (slots back)");
    dialog_.clear();dialogUp_=false;return out;}
std::vector<std::string> Lab::unlock(const char* why){
    std::vector<std::string> out;if(!lock_)return out;
#ifndef MUTANT_UIPROBE_CONTROL
    if(!lock_->control)
#endif
        n_.unlock(lock_->pc,LockId);
    out.push_back(std::string("UIPROBE lock off why=")+why+" mode="+(lock_->control?"none":lock_->all?"all":"dpad")+" pc="+hex(lock_->pc));
    lock_.reset();return out;}
std::vector<std::string> Lab::shutdown(){
    std::vector<std::string> out;if(!bound_)return out;
    if(lock_)for(auto& l:unlock("unload"))out.push_back(l);
    if(dialogUp_){n_.dialogRestore();dialog_.clear();dialogUp_=false;out.push_back("UIPROBE dialog slots back (unload)");}
    return out;}

std::vector<std::string> Lab::frame(const Frame& f){
    std::vector<std::string> out;if(!bound_)return out;
    if(timer_.entry){
#ifndef MUTANT_UIPROBE_WORLD
        if(f.world!=timer_.world)for(auto& l:stopTimer(f,"world changed"))out.push_back(l);
        else
#endif
        if(!timerListed(*f.s,timer_.T,timer_.entry)
#ifdef MUTANT_UIPROBE_LISTED
           &&false
#endif
        ){out.push_back("UIPROBE timer gone: the entry left T's lists (the game removed it); forgotten without a write");timer_=Timer{};}
        else if(f.now>=timer_.until)for(auto& l:stopTimer(f,"time up"))out.push_back(l);
        else n_.writeF32(timer_.entry+EntryLeft,float(timer_.until-f.now));}
    if(trackerUntil_>0){
        if(f.now>=trackerUntil_){trackerUntil_=0;out.push_back("UIPROBE tracker watch end");}
        else{std::string why;const auto L=hudLogic(*f.s,f.base,TrackerVtable,why);
            if(L){int32_t st=-1;const auto lines=trackerLines(*f.s,f.base,*L,st);std::vector<std::string> now;for(const auto& t:lines)now.push_back(t.where+"="+t.text);
                now.push_back("state="+std::to_string(st));
                if(now!=trackerLast_){out.push_back("UIPROBE tracker changed t="+num(f.now)+" state="+std::to_string(st));
                    for(size_t i=0;i<lines.size();++i)if(i>=trackerLast_.size()||trackerLast_[i]!=now[i])out.push_back("UIPROBE tracker line "+lines[i].where+" el="+hex(lines[i].element)+" text=\""+lines[i].text+"\"");
                    trackerLast_=now;}}}}
    if(inputUntil_>0){
        if(f.now>=inputUntil_){inputUntil_=0;inputLast_.reset();input2Last_.reset();out.push_back("UIPROBE input end");}
        else if(const auto snap=readInput(f)){
            const int any=snap->anyNow*2+snap->any;
            if(any!=anyLast_){out.push_back("UIPROBE input any t="+num(f.now)+" now="+std::to_string(snap->anyNow)+" ever="+std::to_string(snap->any));anyLast_=any;}
            if(snap->at2&&input2Last_&&snap->held2!=*input2Last_){const auto d2=diffBits(*input2Last_,snap->held2);
                out.push_back("UIPROBE input second t="+num(f.now)+" at="+hex(snap->at2)+" held_on="+bitList(d2.on)+" held_off="+bitList(d2.off));}
            if(snap->at2)input2Last_=snap->held2;
            const std::array<uint32_t,InputWords> none{};const bool edges=snap->pressed!=none||snap->released!=none;
            if(inputLast_&&(snap->held!=*inputLast_||edges)){
                const auto d=diffBits(*inputLast_,snap->held);
                out.push_back("UIPROBE input t="+num(f.now)+" held_on="+bitList(d.on)+" held_off="+bitList(d.off)+" pressed="+bitList(diffBits(none,snap->pressed).on)+
                    " released="+bitList(diffBits(none,snap->released).on)+" device="+(f.device?std::to_string(*f.device):std::string("unknown")));
                inputLast_=snap->held;}
            if(f.now>=inputHoldNext_){inputHoldNext_=f.now+0.5;
                const auto held=diffBits(none,snap->held).on;
                if(!held.empty()){std::string l="UIPROBE input hold t="+num(f.now);size_t k=0;
                    for(auto fn:held){if(fn>=InputFunctions||++k>16)break;const auto sec=rd<float>(*f.s,snap->at+InputHoldSeconds+4ull*fn);l+=" "+hex(fn)+"="+(sec?num(*sec):std::string("?"));}
                    out.push_back(l);}}}}
    for(auto& l:hud_.poll(f))out.push_back(l);
    if(dialogUp_){
        for(auto& l:dialog_.drain())out.push_back(l);
        const uint64_t U=hub(f);const auto dlg=U?ptrAt(*f.s,U+HubDialog):std::nullopt;
        const auto up=dlg?rd<uint8_t>(*f.s,*dlg+DlgUp):std::nullopt;const auto cur=U?rd<uint64_t>(*f.s,U+HubMenuCurrent):std::nullopt;const auto pend=U?rd<uint64_t>(*f.s,U+HubMenuPending):std::nullopt;
        const bool current=dlg&&((cur&&*cur==*dlg)||(pend&&*pend==*dlg));
        if(current&&!dialogSeen_){dialogSeen_=true;out.push_back("UIPROBE dialog current t="+num(f.now));}
        const std::string ps=pauseState(*f.s,f.base);
        if(ps!=pauseLast_){out.push_back("UIPROBE dialog pause t="+num(f.now)+" "+ps+" busy="+(U?(n_.busy()?"1":"0"):"?"));pauseLast_=ps;}
        const bool closed=!dlg||!up||(!*up&&!current);
#ifndef MUTANT_UIPROBE_DIALOG_RESTORE
        if(closed&&(dialogSeen_||f.now-dialogSince_>=3))for(auto& l:endDialog(dialogSeen_?"closed":"never became the current menu"))out.push_back(l);
#endif
    }
    if(lock_){
        std::string why;const auto pc=controller(*f.s,f.base,why);
        if(f.world!=lock_->world||!pc||*pc!=lock_->pc){
            if(pc&&*pc==lock_->pc)for(auto& l:unlock("world changed"))out.push_back(l);
            else{out.push_back("UIPROBE lock forgotten: the controller changed ("+hex(lock_->pc)+" -> "+hex(pc.value_or(0))+"); not touched");lock_.reset();}}
#ifndef MUTANT_UIPROBE_LOCK_END
        else if(f.now>=lock_->until)for(auto& l:unlock("time up"))out.push_back(l);
#endif
        else if(f.now>=lock_->next){lock_->next=f.now+0.5;
            out.push_back("UIPROBE lock t="+num(f.now)+" pos="+(f.position?num((*f.position)[0])+","+num((*f.position)[1])+","+num((*f.position)[2]):std::string("?"))+" table="+lockTable(*f.s,lock_->pc)+
                " effect="+lockEffect(*f.s,lock_->pc));}}
    if(bridgeOn_){
        const uint64_t U=hub(f);const auto top=U?ptrAt(*f.s,U+HubTopMenu):std::nullopt;const auto v=top?rd<uint8_t>(*f.s,*top+TopMenuBridge):std::nullopt;
        if(v&&*v!=0){
            if(int(*v)!=bridgeLast_)out.push_back("UIPROBE bridge t="+num(f.now)+" status="+std::to_string(*v)+" forced=0 menu_current="+hex(rd<uint64_t>(*f.s,U+HubMenuCurrent).value_or(0)));
            if(!bridgeSaved_)bridgeSaved_=*v;
            n_.writeU8(*top+TopMenuBridge,0);}
        bridgeLast_=v?int(*v):-1;}
    if(scan_.running()&&!scan_.step(*f.s,ScanBytesPerTick)){
        size_t checked=0;for(auto h:scan_.hits()){const bool ok=looksLikeDataSource(*f.s,h);if(ok){++checked;if(!ds_)ds_=h;}
            out.push_back("UIPROBE ds hit at="+hex(h)+" datasource="+(ok?"1":"0"));}
        out.push_back("UIPROBE ds scan done scanned="+std::to_string(scan_.scanned()>>20)+"MB unreadable="+std::to_string(scan_.unreadable()>>20)+"MB hits="+std::to_string(scan_.hits().size())+
            " checked="+std::to_string(checked)+" first="+hex(ds_));}
    return out;}

// ---- Windows: the game's calls ----
#ifdef _WIN32
namespace {
// The hooks the probe puts in: the info log's pre-update slot (.rdata vtable), the dialogue DataSource's fill slot (.rdata
// vtable) and OnDecide's reflected method slot (.data). Each is written only when it holds the game's value or the probe's.
namespace hk {
std::mutex code;const discovery::Sampler* s=nullptr;uint64_t base=0;
std::atomic<Hud*> hud{nullptr};bool hudIn=false;
std::atomic<HudTap> tap{nullptr};std::atomic<void*> tapCtx{nullptr};
std::atomic<Dialog*> dialog{nullptr};bool decideIn=false,fillIn=false;
}
void writeCode(uint64_t at,const void* p,size_t n){
    DWORD old=0,ignored=0;if(!VirtualProtect(reinterpret_cast<void*>(at),n,PAGE_READWRITE,&old))throw std::runtime_error("the slot cannot be written");
    std::memcpy(reinterpret_cast<void*>(at),p,n);VirtualProtect(reinterpret_cast<void*>(at),n,old,&ignored);}
uint64_t slotValue(uint64_t at){uint64_t v=0;std::memcpy(&v,reinterpret_cast<const void*>(at),8);return v;}
void tapUpdate(uint64_t logic);
void preUpdate(uint64_t logic,uint64_t){
    tapUpdate(logic);
    try{if(auto* h=hk::hud.load(std::memory_order_acquire))h->hook(*hk::s,hk::base,logic,double(GetTickCount64())/1000.0,uint32_t(GetCurrentThreadId()));}catch(...){}}
void tapUpdate(uint64_t logic){
    try{if(const HudTap t=hk::tap.load(std::memory_order_acquire))t(hk::tapCtx.load(std::memory_order_acquire),logic);}catch(...){}}
using TextHolder=uint64_t;
void dsFill(uint64_t ds){
    const uint64_t b=hk::base;
    reinterpret_cast<void(*)(uint64_t)>(b+DsFillRva)(ds);
    try{
        Dialog* d=hk::dialog.load(std::memory_order_acquire);if(!d)return;
        const auto rows=d->extraRows(ds);if(rows.empty())return;
        using ChildFn=uint64_t(*)(uint64_t,uint64_t,const uint32_t*,int32_t);const auto child=reinterpret_cast<ChildFn>(b+ChildRva);
        const auto chars=reinterpret_cast<void(*)(uint64_t,const char*)>(b+AssignCharsRva);
        const auto make=reinterpret_cast<void(*)(TextHolder*,const char16_t*)>(b+MakeStringRva);const auto drop=reinterpret_cast<void(*)(TextHolder*)>(b+ReleaseRva);
        const auto assign=reinterpret_cast<void(*)(uint64_t,const TextHolder*)>(b+AssignRva);
        size_t added=0;
        for(size_t k=0;k<rows.size();++k){
            const uint32_t hi=HashSlctItem,hv=HashIsVisible,ht=HashItemText;
            const uint64_t node=child(ds+DsTree,ds+DsRootNode,&hi,int32_t(3+k));if(!node)break;
            const uint64_t v=child(ds+DsTree,node,&hv,0);const uint64_t t=child(ds+DsTree,node,&ht,0);if(!v||!t)break;
            *reinterpret_cast<uint8_t*>(v+NodeBool)=1;chars(v+NodeValue,"true");*reinterpret_cast<uint8_t*>(v+NodeHasValue)=1;
            TextHolder str=0;make(&str,rows[k].c_str());assign(t+NodeValue,&str);drop(&str);*reinterpret_cast<uint8_t*>(t+NodeHasValue)=1;
            ++added;}
        *reinterpret_cast<uint8_t*>(ds+DsChanged)=1;
        d->note("UIPROBE dialog rows added ds="+hex(ds)+" n="+std::to_string(added)+" of "+std::to_string(rows.size()));
    }catch(...){}}
void onDecide(uint64_t tag,uint64_t a,uint64_t c,uint64_t e){
    const uint64_t b=hk::base;int row=-1;
    try{
        uint64_t view=0;std::memcpy(&view,reinterpret_cast<const void*>(tag+FnSelectView),8);
        if(view)row=reinterpret_cast<int32_t(*)(uint64_t)>(b+FocusedRva)(view);
        Dialog* d=hk::dialog.load(std::memory_order_acquire);
        if(d&&d->decided(row)){
            uint64_t U=0,dlg=0,menu=0;std::memcpy(&U,reinterpret_cast<const void*>(b+HubGlobal),8);
            if(U)std::memcpy(&dlg,reinterpret_cast<const void*>(U+HubDialog),8);
            if(dlg)*reinterpret_cast<uint8_t*>(dlg+DlgUp)=0;
            std::memcpy(&menu,reinterpret_cast<const void*>(b+MenuGlobal),8);
            if(menu)reinterpret_cast<void(*)(uint64_t)>(b+QuitMenuRva)(menu);
            return;}
        if(d)d->note("UIPROBE dialog decide row="+std::to_string(row)+" (not the probe's dialogue: the game's OnDecide goes on)");
    }catch(...){}
    reinterpret_cast<void(*)(uint64_t,uint64_t,uint64_t,uint64_t)>(b+DecideThunk)(tag,a,c,e);}
// The record's callback object: its first virtual function gets the button type (the probe's dialogue only answers here
// when backed out of; a row is taken by OnDecide).
struct Answered;using AnswerFn=void(*)(Answered*,uint8_t);struct Answered {const AnswerFn* table;};
void answeredFn(Answered*,uint8_t type){if(Dialog* d=hk::dialog.load())d->note("UIPROBE dialog callback type="+std::to_string(type));}
const AnswerFn answerTable[1]={answeredFn};Answered answered{answerTable};
bool restoreDialogSlots(){
    bool any=false;const uint64_t b=hk::base;if(!b)return false;
    const uint64_t decide=b+DecideSlot,fill=b+DialogDsVtable+DsFillSlot;
    if(hk::decideIn){if(slotValue(decide)==reinterpret_cast<uint64_t>(&onDecide)){const uint64_t v=b+DecideThunk;writeCode(decide,&v,8);}hk::decideIn=false;any=true;}
    if(hk::fillIn){if(slotValue(fill)==reinterpret_cast<uint64_t>(&dsFill)){const uint64_t v=b+DsFillRva;writeCode(fill,&v,8);}hk::fillIn=false;any=true;}
    hk::dialog.store(nullptr);return any;}
}
#endif
bool shutdown(){
#ifndef _WIN32
    return false;
#else
    std::lock_guard<std::mutex> g(hk::code);bool any=false;
    try{
        if(hk::hudIn&&hk::base){const uint64_t slot=hk::base+InfoLogVtable+PreUpdateSlot;
            if(slotValue(slot)==reinterpret_cast<uint64_t>(&preUpdate)){const uint64_t v=hk::base+PreUpdateOriginal;writeCode(slot,&v,8);}
            hk::hudIn=false;any=true;}
        hk::tap.store(nullptr);hk::hud.store(nullptr);
        any=restoreDialogSlots()||any;
    }catch(...){}
    if(any)Sleep(50);   // a HUD job or menu update still inside a hook returns through this module
    return any;
#endif
}
std::string hudTapOn(const discovery::Sampler& s,HudTap fn,void* ctx){
#ifndef _WIN32
    (void)s;(void)fn;(void)ctx;return "the HUD tap needs Windows";
#else
    std::lock_guard<std::mutex> g(hk::code);
    const uint64_t b=s.base;const uint64_t slot=b+InfoLogVtable+PreUpdateSlot,mine=reinterpret_cast<uint64_t>(&preUpdate);
    uint64_t cur=0,update=0;if(!s.read(slot,&cur,8)||!s.read(b+InfoLogVtable+0x58,&update,8))return "the info log's vtable does not read";
    if(update!=b+0x307a920)return "the info log's vtable is not the expected one";
    hk::s=&s;hk::base=b;
    if(cur!=mine){
        if(cur!=b+PreUpdateOriginal)return "the pre-update slot holds "+hex(cur)+", not the game's";
        try{writeCode(slot,&mine,8);}catch(const std::exception& e){return e.what();}}
    hk::hudIn=true;hk::tapCtx.store(ctx,std::memory_order_release);hk::tap.store(fn,std::memory_order_release);return "";
#endif
}
void hudTapOff(){
#ifdef _WIN32
    hk::tap.store(nullptr,std::memory_order_release);
#endif
}
Native native(const discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("the UI probe's native calls need Windows");
#else
    if(const auto why=checkPins(s,s.base);!why.empty())throw std::runtime_error(why);
    const uint64_t b=s.base;const auto* sp=&s;
    using StrFn=void(*)(void*,const char16_t*);using ReleaseFn=void(*)(void*);
    using AddFn=void(*)(void*,void*,uint32_t,uint8_t,uint8_t,uint8_t,float,uint32_t,uint32_t*);
    using AllocFn=uint64_t*(*)(uint64_t);using PurposeFn=void(*)(uint64_t,void*);using ShowFn=void(*)(uint64_t,uint8_t,uint8_t);using RemoveFn=void(*)(uint64_t*);
    using GuideShowFn=void(*)(uint64_t);using GuideHideFn=void(*)(uint64_t,uint8_t);using SetTextFn=void(*)(uint64_t,void*);using SubFn=void(*)(const char16_t*,float);
    using TelopFn=void(*)(int,float,float,const char16_t*,const char16_t*,float);using HideFn=void(*)(int,uint8_t);
    const auto make=reinterpret_cast<StrFn>(b+MakeStringRva);const auto release=reinterpret_cast<ReleaseFn>(b+ReleaseRva);
    Native n;
    n.caption=[b,sp](const std::u16string& title,const std::u16string& body){
        uint64_t owner=0,telops=0;if(!sp->read(b+HubGlobal,&owner,8)||!owner||!sp->read(owner+HubTelop,&telops,8)||!telops)return false;
        reinterpret_cast<TelopFn>(b+0x3055f40)(0,140.f,560.f,title.c_str(),body.c_str(),60.f);return true;};
    n.captionHide=[b]{reinterpret_cast<HideFn>(b+0x3054b10)(0,1);};
    n.info=[b,sp,make,release](const std::u16string& text,uint8_t colour)->bool{
        namespace nt=mod::notice;
        uint64_t owner=0,hud=0,vtable=0,clock=0;double now=0;
        if(!sp->read(b+HubGlobal,&owner,8)||!owner||!sp->read(owner+HubInfoLog,&hud,8)||!hud||!sp->read(hud,&vtable,8)||vtable!=b+nt::HudVtable)return false;
        if(!sp->read(b+nt::UiClockSlot,&clock,8)||!clock||!sp->read(clock+0xd0,&now,8)||!(now>=0&&now<1e9))return false;
        uint32_t states=nt::States;auto* lock=reinterpret_cast<SRWLOCK*>(hud+nt::QueueLock);
        alignas(16) unsigned char str[16]{};make(str,text.c_str());
        AcquireSRWLockExclusive(lock);
        reinterpret_cast<AddFn>(b+InfoAddRva)(reinterpret_cast<void*>(hud+nt::Queue),str,nt::NoticeId,0,colour,nt::Sound,float(now),0,&states);
        ReleaseSRWLockExclusive(lock);release(str);return true;};
    n.timerAdd=[b](uint64_t T,uint32_t kind)->uint64_t{const auto slot=reinterpret_cast<AllocFn>(b+(kind?TimerAlloc1:TimerAlloc0))(T);return slot?*slot:0;};
    n.timerText=[b,make](uint64_t e,const std::u16string& t){alignas(16) unsigned char str[16]{};make(str,t.c_str());reinterpret_cast<PurposeFn>(b+TimerPurpose)(e,str);};   // consumed by the callee
    n.timerShow=[b](uint64_t e,bool on){reinterpret_cast<ShowFn>(b+TimerShow)(e,on?1:0,0);};
    n.timerRemove=[b](uint64_t e){uint64_t holder=e;reinterpret_cast<RemoveFn>(b+TimerRemove)(&holder);};
    n.timerHold=[](uint64_t e){InterlockedIncrement(reinterpret_cast<volatile LONG*>(e));};
    n.writeF32=[](uint64_t at,float v){
        MEMORY_BASIC_INFORMATION m{};
        if(!at||(at&3)||!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof m)||m.State!=MEM_COMMIT||!(m.Protect&(PAGE_READWRITE|PAGE_EXECUTE_READWRITE)))return false;
        std::memcpy(reinterpret_cast<void*>(at),&v,4);return true;};
    n.allocate=[](size_t bytes)->uint64_t{void* p=VirtualAlloc(nullptr,bytes,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);return reinterpret_cast<uint64_t>(p);};
    n.writeBytes=[](uint64_t at,const std::vector<uint8_t>& v){std::memcpy(reinterpret_cast<void*>(at),v.data(),v.size());return true;};
    n.guideShow=[b](uint64_t g){reinterpret_cast<GuideShowFn>(b+GuideShowRva)(g);};
    n.guideHide=[b](uint64_t g){reinterpret_cast<GuideHideFn>(b+GuideHideRva)(g,0);};
    n.setText=[b,make,release](uint64_t el,const std::u16string& t){alignas(16) unsigned char str[16]{};make(str,t.c_str());reinterpret_cast<SetTextFn>(b+SetTextRva)(el,str);release(str);};
    n.subtitle=[b](const std::u16string& t,float sec){reinterpret_cast<SubFn>(b+SubtitleRva)(t.c_str(),sec);};
    n.regions=[]{
        std::vector<Region> out;MEMORY_BASIC_INFORMATION m{};uint64_t a=0x10000;
        while(a<0x7fffffff0000ULL&&VirtualQuery(reinterpret_cast<void*>(a),&m,sizeof m)==sizeof m){
            const uint64_t start=reinterpret_cast<uint64_t>(m.BaseAddress),size=m.RegionSize;
            if(m.State==MEM_COMMIT&&m.Type==MEM_PRIVATE&&(m.Protect&0xff)==PAGE_READWRITE&&!(m.Protect&PAGE_GUARD))out.push_back({start,size});
            if(!size||start+size<=a)break;
            a=start+size;}
        return out;};
    // G: the HUD canvas.
    n.hudHook=[b,sp](Hud* h)->std::string{
        std::lock_guard<std::mutex> g(hk::code);
        const uint64_t slot=b+InfoLogVtable+PreUpdateSlot,mine=reinterpret_cast<uint64_t>(&preUpdate);
        uint64_t cur=0,update=0;if(!sp->read(slot,&cur,8)||!sp->read(b+InfoLogVtable+0x58,&update,8))return "the info log's vtable does not read";
        if(update!=b+0x307a920)return "the info log's vtable is not the expected one";
        hk::s=sp;hk::base=b;hk::hud.store(h,std::memory_order_release);
        if(cur==mine){hk::hudIn=true;return "";}
        if(cur!=b+PreUpdateOriginal){hk::hud.store(nullptr);return "the pre-update slot holds "+hex(cur)+", not the game's";}
        try{writeCode(slot,&mine,8);}catch(const std::exception& e){hk::hud.store(nullptr);return e.what();}
        hk::hudIn=true;return "";};
    n.makeText=[b](uint64_t H,uint64_t stock,const std::vector<Write>& ws)->uint64_t{
        auto build=[&](uint64_t from)->uint64_t{
            void* p=VirtualAlloc(nullptr,TextResSize,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);if(!p)return 0;const uint64_t r=reinterpret_cast<uint64_t>(p);
            reinterpret_cast<void(*)(uint64_t)>(b+TextResCtorRva)(r);
            for(const auto& w:ws)std::memcpy(reinterpret_cast<void*>(r+w.offset),w.bytes.data(),w.bytes.size());
            uint64_t tf=0;std::memcpy(&tf,reinterpret_cast<const void*>(from+TrTypeface),8);
            std::memcpy(reinterpret_cast<void*>(r+TrTypeface),&tf,8);if(tf)InterlockedIncrement(reinterpret_cast<volatile LONG*>(tf+0x18));
            reinterpret_cast<void(*)(uint64_t,uint64_t)>(b+StringCopyRva)(r+TrStyle,from+TrStyle);
            return r;};
        const uint64_t r=build(stock);if(!r)return 0;
        const auto factory=reinterpret_cast<uint64_t(*)(uint64_t,uint64_t,uint64_t)>(b+FactoryRva);
        if(!boxedText.load())return factory(r,H,0);
        // Our own layer holding the text: its children array is {count,capacity,data} at +0x68 (the factory reads it that way).
        void* lp=VirtualAlloc(nullptr,LayerResSize,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);void* ap=VirtualAlloc(nullptr,16,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
        if(!lp||!ap)return 0;
        const uint64_t lr=reinterpret_cast<uint64_t>(lp);
        reinterpret_cast<void(*)(uint64_t,uint64_t)>(b+LayerResCtorRva)(0,lr);
        const uint32_t refs=RefCount;std::memcpy(reinterpret_cast<void*>(lr+TrRefs),&refs,4);
        std::memcpy(ap,&r,8);
        const int32_t one[2]={1,1};std::memcpy(reinterpret_cast<void*>(lr+LrChildren),one,8);std::memcpy(reinterpret_cast<void*>(lr+LrChildren+8),&ap,8);
        const uint64_t root=factory(lr,H,0);if(!root)return 0;
        alignas(8) float z[2]={CanvasWidth,CanvasHeight};const uint64_t vt=*reinterpret_cast<const uint64_t*>(root);
        reinterpret_cast<void(*)(uint64_t,float*)>(*reinterpret_cast<const uint64_t*>(vt+SizeSlot))(root,z);
        return root;};
    n.addRoot=[b](uint64_t H,int layer,uint64_t el){reinterpret_cast<void(*)(uint64_t,int32_t,uint64_t)>(b+AddRootRva)(H,layer,el);};
    n.removeRoot=[b](uint64_t H,int layer,uint64_t el){reinterpret_cast<void(*)(uint64_t,int32_t,uint64_t)>(b+RemoveRootRva)(H,layer,el);};
    n.showElement=[b](uint64_t el,bool on,float fade){reinterpret_cast<void(*)(uint64_t,uint8_t,float)>(b+ShowElementRva)(el,on?1:0,fade);};
    n.cloneElement=[b](uint64_t parent,uint64_t res)->uint64_t{return reinterpret_cast<uint64_t(*)(uint64_t,uint64_t)>(b+CloneRva)(parent,res);};
    n.removeChild=[b](uint64_t parent,int i){reinterpret_cast<void(*)(uint64_t,int32_t)>(b+RemoveChildRva)(parent,i);};
    n.setPosition=[b](uint64_t el,float x,float y){alignas(16) float p[4];std::memcpy(p,reinterpret_cast<const void*>(el+ElPosition),sizeof p);p[0]=x;p[1]=y;
        reinterpret_cast<void(*)(uint64_t,float*)>(b+PositionRva)(el,p);};
    n.setSize=[](uint64_t el,float w,float h){alignas(8) float z[2]={w,h};const uint64_t vt=*reinterpret_cast<const uint64_t*>(el);
        reinterpret_cast<void(*)(uint64_t,float*)>(*reinterpret_cast<const uint64_t*>(vt+SizeSlot))(el,z);};
    // Menus.
    n.busy=[b,sp]{uint64_t U=0;if(!sp->read(b+HubGlobal,&U,8)||!U)return true;return reinterpret_cast<uint8_t(*)(uint64_t,uint8_t)>(b+BusyRva)(U,0)!=0;};
    n.dialogOpen=[b,sp](Dialog* d,const std::vector<std::u16string>& rows,const std::u16string& body,bool pause)->std::string{
        uint64_t U=0,dlg=0;uint8_t up=1;int32_t waiting=1;
        if(!sp->read(b+HubGlobal,&U,8)||!U||!sp->read(U+HubDialog,&dlg,8)||!dlg)return "no dialogue object";
        if(!sp->read(dlg+DlgUp,&up,1)||up||!sp->read(dlg+DlgWaiting,&waiting,4)||waiting)return "the dialogue is up or has a queue";
        {std::lock_guard<std::mutex> g(hk::code);
            const uint64_t decide=b+DecideSlot,fill=b+DialogDsVtable+DsFillSlot;
            const uint64_t myDecide=reinterpret_cast<uint64_t>(&onDecide),myFill=reinterpret_cast<uint64_t>(&dsFill);
            const uint64_t cd=slotValue(decide),cf=slotValue(fill);
            if(cd!=b+DecideThunk&&cd!=myDecide)return "OnDecide's method slot holds "+hex(cd);
            if(cf!=b+DsFillRva&&cf!=myFill)return "the dialogue DataSource's fill slot holds "+hex(cf);
            hk::s=sp;hk::base=b;d->want(rows);hk::dialog.store(d,std::memory_order_release);
            try{if(cd!=myDecide)writeCode(decide,&myDecide,8);hk::decideIn=true;if(cf!=myFill)writeCode(fill,&myFill,8);hk::fillIn=true;}
            catch(const std::exception& e){restoreDialogSlots();return e.what();}}
        using Text=uint64_t;
        const auto fillRec=reinterpret_cast<void(*)(uint64_t,void*,uint8_t)>(b+FillRecordRva);
        const auto make=reinterpret_cast<void(*)(Text*,const char16_t*)>(b+MakeStringRva);const auto drop=reinterpret_cast<void(*)(Text*)>(b+ReleaseRva);
        const auto assign=reinterpret_cast<void(*)(Text*,const Text*)>(b+AssignRva);const auto empty=reinterpret_cast<void(*)(Text*)>(b+EmptyStringRva);
        alignas(16) uint8_t record[0x48]{};auto field=[&](size_t at){return reinterpret_cast<Text*>(record+at);};
        for(size_t at:{0x10,0x18,0x20,0x28})empty(field(at));
        const size_t shown=std::min<size_t>(rows.size(),3);const uint8_t kind=shown==1?0:shown==2?3:4;   // OK, Yes/No, Yes/No/Cancel
        fillRec(dlg,record,kind);
        auto put=[&](size_t at,const std::u16string& text){Text t=0;make(&t,text.c_str());assign(field(at),&t);drop(&t);};
        for(size_t i=0;i<shown;++i)put(0x10+8*i,rows[i]);
        put(0x28,body);
        record[0x3a]=1;Answered* cb=&answered;std::memcpy(record+0x40,&cb,8);
        // 0x30f3540's non-queued branch with our PauseGame.
        *reinterpret_cast<uint16_t*>(dlg+DlgUp)=1;*reinterpret_cast<uint8_t*>(dlg+DlgAnswer)=0;
        reinterpret_cast<void(*)(uint64_t,void*)>(b+CopyRecordRva)(dlg+DlgRecord,record);
        const uint64_t res=reinterpret_cast<uint64_t(*)(uint64_t)>(b+MenuResourceRva)(U);
        uint64_t page=0;std::memcpy(&page,reinterpret_cast<const void*>(res+PageDialog),8);
        reinterpret_cast<void(*)(uint64_t,uint64_t,uint64_t,uint8_t)>(b+OpenPageRva)(U,dlg,page,pause?1:0);
        const uint64_t ctx=reinterpret_cast<uint64_t(*)()>(b+FactContextRva)();uint64_t fact=0;std::memcpy(&fact,reinterpret_cast<const void*>(res+FactOpened),8);
        reinterpret_cast<void(*)(uint64_t,uint8_t,uint64_t)>(b+SetFactRva)(fact,1,ctx);
        for(size_t at:{0x28,0x20,0x18,0x10})drop(field(at));
        return "";};
    n.dialogRestore=[]{std::lock_guard<std::mutex> g(hk::code);try{if(restoreDialogSlots())Sleep(0);}catch(...){}};
    n.quitMenu=[b,sp]{uint64_t menu=0;if(sp->read(b+MenuGlobal,&menu,8)&&menu)reinterpret_cast<void(*)(uint64_t)>(b+QuitMenuRva)(menu);};
    n.pauseMenu=[b,sp]{uint64_t U=0,info=0;if(sp->read(b+HubGlobal,&U,8)&&U&&sp->read(U+HubPauseInfo,&info,8)&&info)reinterpret_cast<void(*)(uint64_t)>(b+PauseOpenRva)(info);};
    n.lock=[b](uint64_t pc,uint32_t id,bool all,const std::array<uint32_t,InputWords>& mask){
        if(all){reinterpret_cast<void(*)(uint64_t,uint32_t,uint8_t)>(b+LockAllRva)(pc,id,0);return;}
        alignas(8) std::array<uint32_t,12> a{},none{};std::copy(mask.begin(),mask.end(),a.begin());
        reinterpret_cast<void(*)(uint64_t,uint32_t,const uint32_t*,int32_t,const uint32_t*,int32_t,uint8_t)>(b+LockMaskRva)(pc,id,a.data(),0,none.data(),0,0);};
    n.unlock=[b](uint64_t pc,uint32_t id){reinterpret_cast<void(*)(uint64_t,uint32_t)>(b+UnlockRva)(pc,id);};
    n.writeU8=[](uint64_t at,uint8_t v){
        MEMORY_BASIC_INFORMATION m{};
        if(!at||!VirtualQuery(reinterpret_cast<void*>(at),&m,sizeof m)||m.State!=MEM_COMMIT||!(m.Protect&(PAGE_READWRITE|PAGE_EXECUTE_READWRITE)))return false;
        *reinterpret_cast<uint8_t*>(at)=v;return true;};
    return n;
#endif
}
}
