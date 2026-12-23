#include "pad.h"
#include "ui.h"
#include <cmath>
#include <cstdio>
#include <map>
#include <sstream>
#include <stdexcept>
namespace mod::pad {
namespace {
const std::map<std::string,uint16_t> Buttons={{"UP",0x1},{"DOWN",0x2},{"LEFT",0x4},{"RIGHT",0x8},{"START",0x10},{"BACK",0x20},
    {"LS",0x40},{"RS",0x80},{"LB",0x100},{"RB",0x200},{"A",0x1000},{"B",0x2000},{"X",0x4000},{"Y",0x8000}};
void fail(size_t n,const std::string& why){throw std::runtime_error("pad script line "+std::to_string(n)+": "+why);}
void buttons(const std::string& word,Gamepad& g,size_t n){
    std::stringstream s(word);std::string b;
    while(std::getline(s,b,'+')){
        if(b=="LT")g.leftTrigger=255;else if(b=="RT")g.rightTrigger=255;
        else {auto it=Buttons.find(b);if(it==Buttons.end())fail(n,"unknown button "+b);g.buttons|=it->second;}
    }
}
uint32_t duration(const std::string& word,size_t n){
    if(word.empty()||word.size()>6||word.find_first_not_of("0123456789")!=std::string::npos)fail(n,"duration must be whole ms");
    auto ms=std::stoul(word);
#ifndef MUTANT_PADSCRIPT_BOUNDS
    if(!ms||ms>MaxStepMs)fail(n,"duration out of range");
#endif
    return uint32_t(ms);
}
int16_t axis(const std::string& word,size_t n){
    size_t used=0;double v=0;
    if(word.empty()||word.size()>8||word.find_first_not_of("-.0123456789")!=std::string::npos)fail(n,"axis must be a decimal number");
    try{v=std::stod(word,&used);}catch(const std::exception&){fail(n,"axis must be a number");}
    if(used!=word.size()||!std::isfinite(v)||v<-1||v>1)fail(n,"axis must be in [-1,1]");
    return int16_t(std::lround(v*32767));
}
const std::map<std::string,uint8_t> KeyNames={{"SPACE",0x20},{"ENTER",0x0d},{"ESC",0x1b},{"TAB",0x09},{"BACK",0x08},{"SHIFT",0x10},
    {"CTRL",0x11},{"ALT",0x12},{"UP",0x26},{"DOWN",0x28},{"LEFT",0x25},{"RIGHT",0x27},{"PGUP",0x21},{"PGDN",0x22},{"DELETE",0x2e},{"PLUS",0xbb},{"MINUS",0xbd}};
void keys(const std::string& word,Keys& k,size_t n){
    std::stringstream s(word);std::string b;
    while(std::getline(s,b,'+')){
        unsigned vk=0;
        if(b=="LMB"||b=="RMB"||b=="MMB"){k.mouseButtons|=b[0]=='L'?1:b[0]=='R'?2:4;continue;}   // held with the keys
        if(b.size()==1&&((b[0]>='A'&&b[0]<='Z')||(b[0]>='0'&&b[0]<='9')))vk=uint8_t(b[0]);
        else if(b.size()>=2&&b.size()<=3&&b[0]=='F'&&b.find_first_not_of("0123456789",1)==std::string::npos){
            auto f=std::stoul(b.substr(1));if(f<1||f>12)fail(n,"unknown key "+b);vk=0x6f+unsigned(f);}
        else if(b.size()==3&&b[0]=='x'&&b.find_first_not_of("0123456789abcdefABCDEF",1)==std::string::npos)vk=unsigned(std::stoul(b.substr(1),nullptr,16));
        else {auto it=KeyNames.find(b);if(it==KeyNames.end())fail(n,"unknown key "+b);vk=it->second;}
        // Mouse buttons are not keys here (click), and 0xff is not a key.
        if(vk<8||vk>0xfe)fail(n,"key out of range "+b);
        if(k.count>=MaxKeys)fail(n,"too many keys");
        bool seen=false;for(size_t i=0;i<k.count;++i)seen=seen||k.vk[i]==vk;
        if(!seen)k.vk[k.count++]=uint8_t(vk);
    }
    if(!k.count&&!k.mouseButtons)fail(n,"no key");
}
// A point step's coordinate: a decimal fraction of the client area in [0,1], kept in 1/PointScale.
uint16_t fraction(const std::string& word,size_t n){
    size_t used=0;double v=-1;
    if(word.empty()||word.size()>8||word.find_first_not_of(".0123456789")!=std::string::npos)fail(n,"point must be a decimal fraction");
    try{v=std::stod(word,&used);}catch(const std::exception&){fail(n,"point must be a number");}
#ifndef MUTANT_PADSCRIPT_POINT_BOUNDS
    if(used!=word.size()||!std::isfinite(v)||v<0||v>1)fail(n,"point must be in [0,1]");
#endif
    return uint16_t(std::lround(v*PointScale));
}
int16_t speed(const std::string& word,size_t n){
    if(word.empty()||word.size()>6||word.find_first_not_of("0123456789",word[0]=='-'?1:0)!=std::string::npos||word=="-")fail(n,"mouse speed must be whole counts per second");
    auto v=std::stol(word);if(v<-MaxMouseSpeed||v>MaxMouseSpeed)fail(n,"mouse speed out of range");
    return int16_t(v);
}
double number(const std::string& word,size_t n){
    size_t used=0;double v=0;
    if(word.empty()||word.size()>12||word.find_first_not_of("-.0123456789")!=std::string::npos)fail(n,"until needs a decimal number, not "+word);
    try{v=std::stod(word,&used);}catch(const std::exception&){fail(n,"until needs a number, not "+word);}
    if(used!=word.size()||!std::isfinite(v))fail(n,"until needs a number, not "+word);
    return v;
}
uint32_t whole(const std::string& word,size_t n){
    if(word.empty()||word.size()>10||word.find_first_not_of("0123456789")!=std::string::npos)fail(n,"until needs a whole number, not "+word);
    const auto v=std::stoull(word);if(v>0xffffffffull)fail(n,"until number out of range "+word);
    return uint32_t(v);
}
// The words after `until` into the step.
void until(const std::vector<std::string>& w,Step& s,size_t n){
    auto& c=s.until;for(const auto& x:w)c.text+=(c.text.empty()?"":" ")+x;
    if(w.size()==2&&w[0]=="ui"){if(!ui::validExpression(w[1]))fail(n,"unknown ui state "+w[1]);s.waitUi=w[1];}
    else if(w.size()==4&&w[0]=="near"){c.x=number(w[1],n);c.y=number(w[2],n);c.metres=number(w[3],n);if(c.metres<=0)fail(n,"until near: metres above 0");c.kind=Cond::Near;}
    else if(w.size()==2&&w[0]=="still"){c.ms=duration(w[1],n);if(c.ms>=s.ms)fail(n,"until still: shorter than the step");c.kind=Cond::Still;}
    else if(w.size()==3&&w[0]=="carried"){c.hash=whole(w[1],n);c.count=whole(w[2],n);if(!c.count)fail(n,"until carried: 1 or more");c.kind=Cond::Carried;}
    else fail(n,"until near X Y M | still MS | carried HASH N | ui STATE");
}
std::string fixed(double v){char b[32];std::snprintf(b,sizeof b,"%.1f",v);return b;}
}
bool Judge::check(const Cond& c,size_t step,uint8_t load,const Seen& s,uint64_t now,std::string& value){
    if(step!=step_||load!=load_){step_=step;load_=load;held_=false;}
    if(c.kind==Cond::Carried){
        if(!s.cargo){value="cargo not readable";return false;}
        value="carries "+std::to_string(s.carried);return s.carried>=c.count;
    }
    if(!s.placed){held_=false;value="porter not readable";return false;}
    const std::string at=" at "+fixed(s.x)+","+fixed(s.y)+","+fixed(s.z);
    if(c.kind==Cond::Near){const double d=std::hypot(s.x-c.x,s.y-c.y);value=fixed(d)+" m away"+at;
#ifdef MUTANT_PADSCRIPT_UNTIL_NEAR
        return true;
#else
        return d<c.metres;
#endif
    }
    if(c.kind!=Cond::Still)return false;
    double dz=s.z-z_;
#ifdef MUTANT_PADSCRIPT_UNTIL_FALL
    dz=0;
#endif
    if(!held_||std::hypot(std::hypot(s.x-x_,s.y-y_),dz)>StillM){held_=true;x_=s.x;y_=s.y;z_=s.z;since_=now;}
    value="still for "+std::to_string(now-since_)+" ms"+at;
    return now-since_>=c.ms;
}
std::vector<Step> parse(const std::string& text,const std::string& stamp){
    if(text.size()>MaxBytes)throw std::runtime_error("pad script too large");
    std::vector<Step> steps;std::istringstream in(text);std::string raw;size_t n=0;bool header=false;
    while(std::getline(in,raw)){
        ++n;auto line=raw.substr(0,raw.find('#'));std::istringstream words(line);std::vector<std::string> w;std::string x;
        while(words>>x)w.push_back(x);
        if(w.empty())continue;
        if(!header){
#ifndef MUTANT_PADSCRIPT_STAMP
            if(w.size()!=2||w[0]!="pad"||w[1]!=stamp)fail(n,"first line must be 'pad <run stamp>' of this process");
#endif
            header=true;continue;
        }
        Step s;s.line=line;
        std::vector<std::string> cond;bool conditional=false;
        for(size_t i=1;i<w.size();++i)if(w[i]=="until"){cond.assign(w.begin()+long(i)+1,w.end());w.resize(i);conditional=true;break;}
        if(conditional&&w[0]!="key"&&w[0]!="hold"&&w[0]!="stick"&&w[0]!="look"&&w[0]!="mouse"&&w[0]!="point"&&w[0]!="wait")fail(n,"until does not go with "+w[0]);
        if(w[0]=="press"||w[0]=="hold"){
            if(w.size()!=3)fail(n,w[0]+" BUTTONS MS");
            buttons(w[1],s.pad,n);s.ms=duration(w[2],n);steps.push_back(s);
            if(w[0]=="press"){Step gap;gap.ms=ReleaseGapMs;gap.line="(release)";steps.push_back(gap);}
        } else if(w[0]=="stick"||w[0]=="look"){
            if(w.size()!=4&&!(w[0]=="stick"&&w.size()==5))fail(n,w[0]+" X Y MS"+(w[0]=="stick"?" [BUTTONS]":""));
            auto ax=axis(w[1],n),ay=axis(w[2],n);
            if(w[0]=="stick"){s.pad.lx=ax;s.pad.ly=ay;}else{s.pad.rx=ax;s.pad.ry=ay;}
            s.ms=duration(w[3],n);if(w.size()==5)buttons(w[4],s.pad,n);steps.push_back(s);
        } else if(w[0]=="key"){
            if(w.size()!=3&&!(w.size()==6&&w[3]=="mouse"))fail(n,"key KEYS MS [mouse DX DY]");
            keys(w[1],s.keys,n);s.ms=duration(w[2],n);
            if(w.size()==6){s.keys.mouseX=speed(w[4],n);s.keys.mouseY=speed(w[5],n);}
            steps.push_back(s);
        } else if(w[0]=="wheel"){
            if(w.size()!=3&&w.size()!=4)fail(n,"wheel N MS [KEYS]");
            int notches=0;try{notches=std::stoi(w[1]);}catch(...){fail(n,"wheel notches "+w[1]);}
            if(notches==0||notches<-20||notches>20)fail(n,"wheel notches -20..20, not 0");
            s.keys.wheel=int8_t(notches);s.ms=duration(w[2],n);if(w.size()==4)keys(w[3],s.keys,n);
            steps.push_back(s);
        } else if(w[0]=="tap"||w[0]=="click"){
            if(w.size()!=2&&w.size()!=3)fail(n,w[0]+(w[0]=="tap"?" KEYS [MS]":" L|R|M [MS]"));
            if(w[0]=="tap")keys(w[1],s.keys,n);
            else if(w[1]=="L")s.keys.mouseButtons=1;else if(w[1]=="R")s.keys.mouseButtons=2;else if(w[1]=="M")s.keys.mouseButtons=4;
            else fail(n,"unknown mouse button "+w[1]);
            s.ms=w.size()==3?duration(w[2],n):120;steps.push_back(s);
            Step gap;gap.ms=ReleaseGapMs;gap.line="(release)";steps.push_back(gap);
        } else if(w[0]=="mouse"){
            if(w.size()!=4&&w.size()!=5)fail(n,"mouse DX DY MS [KEYS]");
            s.keys.mouseX=speed(w[1],n);s.keys.mouseY=speed(w[2],n);s.ms=duration(w[3],n);
            if(w.size()==5)keys(w[4],s.keys,n);
            steps.push_back(s);
        } else if(w[0]=="point"){
            if(w.size()!=4&&w.size()!=5)fail(n,"point X Y MS [KEYS]");
            s.keys.point=true;s.keys.pointX=fraction(w[1],n);s.keys.pointY=fraction(w[2],n);s.ms=duration(w[3],n);
            if(w.size()==5)keys(w[4],s.keys,n);
            steps.push_back(s);
        } else if(w[0]=="waitui"){
            if(w.size()!=3)fail(n,"waitui STATE TIMEOUT_MS");
#ifndef MUTANT_PADSCRIPT_WAITUI_NAME
            if(!ui::validExpression(w[1]))fail(n,"unknown ui state "+w[1]);
#endif
            s.waitUi=w[1];s.ms=duration(w[2],n);steps.push_back(s);
        } else if(w[0]=="wait"){
            if(w.size()!=2)fail(n,"wait MS");
            s.ms=duration(w[1],n);steps.push_back(s);
        } else fail(n,"unknown command "+w[0]);
        if(conditional)until(cond,steps.back(),n);
        if(steps.size()>MaxSteps)fail(n,"too many steps");
    }
    if(!header)throw std::runtime_error("pad script empty");
    return steps;
}
bool Player::sample(uint64_t now,Gamepad& out,Keys* keys){
    out={};if(keys)*keys={};
    if(done_)return false;
    if(!started_){started_=true;start_=now;}
    uint64_t at=start_,t=now+skipped_;
    for(size_t i=0;i<steps_.size();++i){
        at+=steps_[i].ms;
#ifndef MUTANT_PADSCRIPT_TIMING
        if(t<at){index_=i;out=steps_[i].pad;if(keys){*keys=steps_[i].keys;keys->wheelStep=uint8_t(loads_*37u+i+1u);if(!keys->wheelStep)keys->wheelStep=1;}return true;}
#else
        if(t<=at){index_=i;out=steps_[i].pad;if(keys){*keys=steps_[i].keys;keys->wheelStep=uint8_t(loads_*37u+i+1u);if(!keys->wheelStep)keys->wheelStep=1;}return true;}
#endif
#ifndef MUTANT_PADSCRIPT_WAITUI_TIMEOUT
        // A waitui or until step that ran its whole time without it: the script stops here, nothing after it is pressed.
        if(steps_[i].waits()&&!met_[i]){index_=i;done_=true;failed_=true;const auto& c=steps_[i].until;
            failure_=(c.text.empty()?"waitui "+steps_[i].waitUi:"until "+c.text)+" not there after "+std::to_string(steps_[i].ms)+" ms";
            if(c.kind!=Cond::None)failure_+=" (last: "+(seen_.empty()?std::string("never looked at"):seen_)+")";
            return false;}
#endif
    }
    index_=steps_.size();done_=true;return false;
}
const std::string* Player::waiting(uint64_t now){
    Gamepad g;
    if(!sample(now,g)||index_>=steps_.size()||steps_[index_].waitUi.empty()||met_[index_])return nullptr;
    return &steps_[index_].waitUi;
}
const Cond* Player::awaiting(uint64_t now){
    Gamepad g;
    if(!sample(now,g)||index_>=steps_.size()||steps_[index_].until.kind==Cond::None||met_[index_])return nullptr;
    return &steps_[index_].until;
}
void Player::met(uint64_t now){
    if(!waiting(now)&&!awaiting(now))return;
    met_[index_]=1;seen_.clear();
#ifndef MUTANT_PADSCRIPT_WAITUI_SKIP
    uint64_t end=start_;for(size_t i=0;i<=index_;++i)end+=steps_[i].ms;
    skipped_+=end-(now+skipped_);
#endif
}
}
