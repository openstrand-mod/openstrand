// Hardware write watch for research (writewatch.h; research/write-watch.md).
#include "writewatch.h"
#include "gamelayout.h"
#include "btareas.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#ifdef _WIN32
#include <windows.h>
#include <intrin.h>
#include <tlhelp32.h>
#include <mutex>
#endif
namespace mod::writewatch {
namespace {
std::vector<std::string> words(const std::string& line){std::istringstream in(line);std::vector<std::string> w;for(std::string t;in>>t;)w.push_back(t);return w;}
// A whole number: 0x.. hex, else decimal; nothing for anything else (a sign, trailing text, overflow).
std::optional<uint64_t> number(const std::string& t,bool hexOnly=false){
    if(t.empty())return std::nullopt;
    const bool hex=t.size()>2&&t[0]=='0'&&(t[1]=='x'||t[1]=='X');
    if(hexOnly&&!hex)return std::nullopt;
    const char* p=t.c_str()+(hex?2:0);if(!*p||*p=='-'||*p=='+')return std::nullopt;
    for(const char* q=p;*q;++q)if(hex?!std::isxdigit(static_cast<unsigned char>(*q)):!std::isdigit(static_cast<unsigned char>(*q)))return std::nullopt;
    if(std::strlen(p)>(hex?16u:19u))return std::nullopt;
    return std::strtoull(p,nullptr,hex?16:10);
}
std::string hex(uint64_t v){char b[24];std::snprintf(b,sizeof b,"0x%llx",static_cast<unsigned long long>(v));return b;}
uint64_t masked(uint64_t v,unsigned len){return len>=8?v:(v&((uint64_t(1)<<(8*len))-1));}
}

// ---- DR7 / DR6 --------------------------------------------------------------------------------------------------
const char* typeName(Type t){return t==Type::Execute?"x":t==Type::ReadWrite?"rw":"w";}
std::optional<uint64_t> lenField(unsigned len){
#ifndef MUTANT_WRITEWATCH_LEN
    switch(len){case 1:return 0;case 2:return 1;case 8:return 2;case 4:return 3;default:return std::nullopt;}
#else
    switch(len){case 1:return 0;case 2:return 1;case 4:return 2;case 8:return 3;default:return std::nullopt;}
#endif
}
uint64_t enableBits(unsigned slot){return slot<Slots?uint64_t(3)<<(2*slot):0;}
uint64_t slotMask(unsigned slot){return slot<Slots?enableBits(slot)|(uint64_t(0xf)<<(16+4*slot)):0;}
uint64_t dr7Bits(unsigned slot,unsigned len,Type type){
    const auto l=lenField(len);if(slot>=Slots||!l)return 0;
    if(type==Type::Execute&&len!=1)return 0;
#ifndef MUTANT_WRITEWATCH_ENABLE
    const uint64_t enable=uint64_t(1)<<(2*slot);
#else
    const uint64_t enable=0;
#endif
#ifndef MUTANT_WRITEWATCH_RW
    const uint64_t rw=uint64_t(type)<<(16+4*slot);
#else
    const uint64_t rw=uint64_t(type)<<(18+4*slot);
#endif
    return enable|rw|(*l<<(18+4*slot));
}
unsigned slotsHit(uint64_t dr6,unsigned ours){
#ifndef MUTANT_WRITEWATCH_BS
    if(dr6&SingleStepBit)return 0;
#endif
#ifndef MUTANT_WRITEWATCH_DR6
    return unsigned(dr6&0xf)&ours;
#else
    (void)ours;return unsigned(dr6&0xf);
#endif
}
Merge merge(uint64_t current,uint64_t ourLast,uint64_t wanted){
    Merge m;m.dr7=current;
    for(unsigned i=0;i<Slots;++i){
        const uint64_t mask=slotMask(i);
#ifndef MUTANT_WRITEWATCH_FOREIGN
        if((current&enableBits(i))&&(current&mask)!=(ourLast&mask)){m.foreign|=1u<<i;continue;}
#endif
        m.dr7=(m.dr7&~mask)|(wanted&mask);
        if((wanted&enableBits(i))||(ourLast&enableBits(i)))m.write|=1u<<i;
    }
    return m;
}
Resume resume(uint64_t dr7,uint64_t dr6,uint64_t eflags,unsigned hit,const std::array<Took,Slots>& took,const std::array<Type,Slots>& type){
    Resume r{dr7,dr6&~uint64_t(0xf|SingleStepBit),eflags};
    for(unsigned i=0;i<Slots;++i){if(!(hit&(1u<<i)))continue;
#ifndef MUTANT_WRITEWATCH_DISARM
        if(took[i]==Took::Limit||took[i]==Took::Late||took[i]==Took::Idle)r.dr7&=~slotMask(i);
#endif
#ifndef MUTANT_WRITEWATCH_RF
        if(type[i]==Type::Execute)r.eflags|=ResumeFlag;
#endif
    }
    return r;
}

// ---- commands -----------------------------------------------------------------------------------------------------
std::optional<Command> parse(const std::string& line,const std::string& stamp){
    auto w=words(line);
#ifndef MUTANT_WRITEWATCH_STAMP
    if(stamp.empty()||w.empty()||w.back()!=stamp)return std::nullopt;
#endif
    if(w.size()<2||(w[0]!="watch"&&w[0]!="watchreport"))return std::nullopt;
    w.pop_back();
    Command c;
    auto bad=[&](const std::string& why){c.error=why;return c;};
    auto slotAt=[&](size_t i)->std::optional<unsigned>{auto n=number(w[i]);if(!n||*n>=Slots)return std::nullopt;return unsigned(*n);};
    if(w[0]=="watchreport"){c.verb=Verb::Report;
        if(w.size()>2)return bad("watchreport [SLOT]");
        if(w.size()==2){c.slot=slotAt(1);if(!c.slot)return bad("SLOT is 0 to 3");}
        return c;}
    if(w.size()<2)return bad("watch ADDR [LEN] [w|rw|x] [SECS] [HITS], watch off [SLOT], watch list");
    if(w[1]=="list"){c.verb=Verb::List;if(w.size()!=2)return bad("watch list");return c;}
    if(w[1]=="selftest"){
        if(w.size()!=2)return bad("watch selftest");
        Arm& a=c.arm;c.verb=Verb::Arm;a.where.base=Base::Image;a.where.value=SelfTestRva;a.where.text="selftest";
#ifndef MUTANT_WRITEWATCH_SELFTEST_TYPE
        a.type=Type::Execute;
#else
        a.type=Type::Write;
#endif
        a.len=1;a.secs=SelfTestSecs;a.hits=SelfTestHits;a.selftest=true;return c;}
    if(w[1]=="off"){c.verb=Verb::Off;
        if(w.size()>3)return bad("watch off [SLOT]");
        if(w.size()==3){c.slot=slotAt(2);if(!c.slot)return bad("SLOT is 0 to 3");}
        return c;}
    c.verb=Verb::Arm;Where& at=c.arm.where;size_t i=1;
    const std::string& b=w[i];
    auto index=[&](size_t k,uint64_t most)->std::optional<uint32_t>{if(k>=w.size())return std::nullopt;auto n=number(w[k]);if(!n||*n>most)return std::nullopt;return uint32_t(*n);};
    if(b.rfind("image+",0)==0){const std::string t=b.substr(6);auto r=number(t.rfind("0x",0)==0||t.rfind("0X",0)==0?t:"0x"+t,true);
        if(!r||!*r||*r>=0x10000000)return bad("image+0xRVA: a hex offset inside the image");
        at.base=Base::Image;at.value=*r;i+=1;}
    else if(b=="porter"){at.base=Base::Porter;i+=1;}
    else if(b=="group"){
        if(w.size()<i+4||w[i+2]!="member")return bad("group G|last member M [actor|entity]");
        if(w[i+1]=="last")at.last=true;else{auto g=index(i+1,0xffffffffu);if(!g)return bad("group G: a registry key, or last");at.group=*g;}
        auto m=index(i+3,255);if(!m)return bad("member M: 0 to 255");
        at.base=Base::Member;at.member=*m;i+=4;
        if(i<w.size()&&(w[i]=="actor"||w[i]=="entity")){at.entity=w[i]=="entity";++i;}}
    else if(b=="body"||b=="gazer"||b=="hunter"){
        auto n=index(i+1,b=="body"?64:1023);if(!n)return bad(b+" N: an index");
        at.base=b=="body"?Base::Body:b=="gazer"?Base::Gazer:Base::Hunter;at.index=*n;i+=2;}
    else if(b=="hit"){
        auto s=index(i+1,Slots-1);if(!s)return bad("hit S REG: S is 0 to 3");
        if(i+2>=w.size())return bad("hit S REG: REG is one of rax rbx rcx rdx rsi rdi r8 r9");
        unsigned r=Regs;for(unsigned k=0;k<Regs;++k)if(w[i+2]==RegNames[k])r=k;
        if(r==Regs)return bad("hit S REG: REG is one of rax rbx rcx rdx rsi rdi r8 r9");
        at.base=Base::Hit;at.index=*s;at.reg=r;i+=3;}
    else{auto a=number(b,true);if(!a)return bad("ADDR: 0xADDRESS, image+0xRVA, porter, group G member M, body N, gazer N, hunter N or hit S REG");
        at.base=Base::Raw;at.value=*a;i+=1;}
    // Steps.
    for(;i<w.size();++i){const std::string& t=w[i];
        if(t=="*"){at.steps.push_back({true,0});continue;}
        if(t[0]!='+'&&t[0]!='-')break;
        auto n=number(t.substr(1),true);if(!n||*n>0x7fffffffull)return bad("an offset is +0xN or -0xN, hex (at most 0x7fffffff)");
        at.steps.push_back({false,t[0]=='-'?-int64_t(*n):int64_t(*n)});}
    for(size_t k=1;k<i;++k){if(k>1)at.text+=' ';at.text+=w[k];}
    // [LEN] [w|rw|x] [SECS] [HITS]
    Arm& a=c.arm;bool lenGiven=false,typeGiven=false;std::vector<uint64_t> numbers;
    for(;i<w.size();++i){const std::string& t=w[i];
        if(t=="w"||t=="rw"||t=="x"){if(typeGiven)return bad("one type: w, rw or x");
            typeGiven=true;a.type=t=="w"?Type::Write:t=="rw"?Type::ReadWrite:Type::Execute;
            if(numbers.size()>1)return bad("[LEN] [w|rw|x] [SECS] [HITS]: the type after LEN");
            if(numbers.size()==1){lenGiven=true;a.len=unsigned(std::min<uint64_t>(numbers[0],99));numbers.clear();}
            continue;}
        auto n=number(t);if(!n)return bad("unexpected '"+t+"'");numbers.push_back(*n);}
    if(!typeGiven&&!numbers.empty()){lenGiven=true;a.len=unsigned(std::min<uint64_t>(numbers[0],99));numbers.erase(numbers.begin());}
    if(numbers.size()>2)return bad("too many numbers: [LEN] [w|rw|x] [SECS] [HITS]");
    if(!numbers.empty()){if(numbers[0]<1||numbers[0]>MaxSecs)return bad("SECS is 1 to 600");a.secs=uint32_t(numbers[0]);}
    if(numbers.size()>1){if(numbers[1]<1||numbers[1]>MaxHits)return bad("HITS is 1 to 1000000");a.hits=uint32_t(numbers[1]);}
    if(a.type==Type::Execute){
#ifndef MUTANT_WRITEWATCH_EXEC_LEN
        if(lenGiven&&a.len!=1)return bad("x watches one instruction: LEN 1");
#endif
        if(!lenGiven)a.len=1;}
    if(!lenField(a.len))return bad("LEN is 1, 2, 4 or 8");
    return c;
}
std::optional<uint64_t> follow(uint64_t start,const std::vector<Step>& steps,const Read8& read8,std::string& why){
    uint64_t at=start;
    for(const auto& s:steps){
        if(!s.deref){at+=uint64_t(s.add);continue;}
        uint64_t p=0;
        if(!read8||!read8(at,p)){why="the pointer at "+hex(at)+" is unreadable";return std::nullopt;}
#ifndef MUTANT_WRITEWATCH_DEREF
        if(!p){why="the pointer at "+hex(at)+" is null";return std::nullopt;}
#endif
        at=p;}
    return at;
}
std::string check(uint64_t address,unsigned len,Type type){
    if(!address)return "a null address";
#ifndef MUTANT_WRITEWATCH_USER
    if(address>UserTop)return "not a user-space address";
#endif
    if(!lenField(len))return "LEN is 1, 2, 4 or 8";
    if(type==Type::Execute&&len!=1)return "x watches one instruction: LEN 1";
#ifndef MUTANT_WRITEWATCH_ALIGN
    if(address%len)return "not aligned to LEN "+std::to_string(len)+" (the CPU would watch "+hex(address&~uint64_t(len-1))+"): a smaller LEN or an aligned address";
#endif
    return "";
}
std::string refusal(const Gate& g){
#ifndef MUTANT_WRITEWATCH_LAB
    if(!g.lab)return "needs puppet_probe and command files (lab only)";
#endif
#ifndef MUTANT_WRITEWATCH_RELEASE
    if(g.release)return "not in a release build";
#endif
    if(!g.engine)return g.engineWhy.empty()?"the debug-register engine is unavailable":g.engineWhy;
    return "";
}

// ---- the hit table ------------------------------------------------------------------------------------------------
namespace {
struct Spin {
    std::atomic_flag& f;bool held=false;
    explicit Spin(std::atomic_flag& x):f(x){for(unsigned i=0;i<SpinTries;++i)if(!f.test_and_set(std::memory_order_acquire)){held=true;return;}}
    ~Spin(){if(held)f.clear(std::memory_order_release);}
};
}
void Table::open(unsigned slot,uint64_t address,unsigned len,Type type,uint32_t limit,uint64_t shadow){
    if(slot>=Slots)return;
    auto& s=s_[slot];
    s.active.store(false,std::memory_order_release);
    for(;;){Spin l(s.lock);if(!l.held)continue;
        s.row.fill(Row{});s.rows=0;s.overflow=0;s.limit=limit;break;}
    s.address.store(address);s.len.store(len);s.type.store(uint8_t(type));s.shadow.store(masked(shadow,len));
    s.hits.store(0);s.busy.store(0);s.late.store(0);
    s.active.store(true,std::memory_order_release);
}
void Table::close(unsigned slot){if(slot<Slots)s_[slot].active.store(false,std::memory_order_release);}
View Table::view(unsigned slot) const{
    View v;if(slot>=Slots)return v;
    const auto& s=s_[slot];
    v.active=s.active.load(std::memory_order_acquire);v.address=s.address.load();v.len=s.len.load();v.type=Type(s.type.load());return v;
}
uint32_t Table::hits(unsigned slot) const{return slot<Slots?s_[slot].hits.load():0;}
Took Table::record(unsigned slot,const Hit& h){
    if(slot>=Slots)return Took::Idle;
    auto& s=s_[slot];
#ifndef MUTANT_WRITEWATCH_IDLE
    if(!s.active.load(std::memory_order_acquire))return Took::Idle;
#endif
    const uint32_t n=s.hits.fetch_add(1)+1;
#ifndef MUTANT_WRITEWATCH_LIMIT
    if(s.limit&&n>s.limit){s.late.fetch_add(1);return Took::Late;}
#endif
    Spin l(s.lock);if(!l.held){s.busy.fetch_add(1);return Took::Busy;}
    const Type type=Type(s.type.load());const unsigned len=s.len.load();
    const uint64_t value=type==Type::Execute?h.value:masked(h.value,len);
#ifndef MUTANT_WRITEWATCH_SHADOW
    const uint64_t before=type==Type::Execute?value:s.shadow.exchange(value);
#else
    const uint64_t before=value;
#endif
#ifndef MUTANT_WRITEWATCH_KEY
    const uint64_t caller=h.depth>1?h.stack[1]:0;
#else
    const uint64_t caller=0;
#endif
    Row* r=nullptr;
    for(uint32_t i=0;i<s.rows;++i)if(s.row[i].rip==h.rip&&s.row[i].caller==caller){r=&s.row[i];break;}
    if(r){++r->count;r->last=value;r->lastTid=h.tid;std::memcpy(r->lastRegs,h.regs,sizeof r->lastRegs);}
    else if(s.rows<MaxRows){r=&s.row[s.rows++];*r=Row{};r->rip=h.rip;r->caller=caller;r->depth=uint8_t(std::min<unsigned>(h.depth,Depth));
        std::memcpy(r->stack,h.stack,sizeof r->stack);r->count=1;r->tid=r->lastTid=h.tid;r->before=before;r->first=r->last=value;
        std::memcpy(r->regs,h.regs,sizeof r->regs);std::memcpy(r->lastRegs,h.regs,sizeof r->lastRegs);}
#ifndef MUTANT_WRITEWATCH_ROWS
    else ++s.overflow;
#endif
    return s.limit&&n==s.limit?Took::Limit:Took::Recorded;
}
bool Table::copy(unsigned slot,Copy& c) const{
    if(slot>=Slots)return false;
    const auto& s=s_[slot];
    Spin l(s.lock);if(!l.held)return false;
    c.view=view(slot);c.hits=s.hits.load();c.limit=s.limit;c.rows=s.rows;c.overflow=s.overflow;c.busy=s.busy.load();c.late=s.late.load();c.row=s.row;
    return true;
}
bool Table::tell(unsigned slot,unsigned row){
    if(slot>=Slots||row>=MaxRows)return false;
    auto& s=s_[slot];
    Spin l(s.lock);if(!l.held)return false;
    s.row[row].told=true;return true;
}

// ---- the controller ---------------------------------------------------------------------------------------------
std::string where(uint64_t at,const Format& f){
    if(f.image&&at>=f.image&&at<f.image+f.imageSize)return "image+"+hex(at-f.image);
    if(f.module){auto m=f.module(at);if(!m.empty())return m;}
    return hex(at);
}
std::string rowLine(unsigned slot,unsigned index,const Row& r,Type type,unsigned len,const Format& f,bool fresh){
    std::ostringstream o;
    o<<"WATCH "<<(fresh?"new ":"")<<"slot "<<slot<<" #"<<index<<" rip "<<where(r.rip,f)<<" count "<<r.count<<" tid "<<r.tid;
    if(r.lastTid!=r.tid)o<<"/"<<r.lastTid;
    if(type!=Type::Execute)o<<" value "<<hex(masked(r.before,len))<<"->"<<hex(masked(r.first,len))<<" last "<<hex(masked(r.last,len));
    o<<" regs";for(unsigned k=0;k<Regs;++k)o<<" "<<RegNames[k]<<"="<<hex(r.regs[k]);
    if(type==Type::Execute&&r.count>1){o<<" last";for(unsigned k=0;k<Regs;++k)o<<" "<<RegNames[k]<<"="<<hex(r.lastRegs[k]);}
    o<<" stack ";for(unsigned k=0;k<r.depth&&k<Depth;++k){if(k)o<<"<";o<<where(r.stack[k],f);}
    if(!r.depth)o<<"none";
    return o.str();
}
std::string selftestVerdict(unsigned slot,uint32_t hits,bool armed,uint32_t tid,const std::string& ended){
    std::ostringstream o;o<<"WATCH selftest slot "<<slot<<" ";
#ifndef MUTANT_WRITEWATCH_VERDICT
    const bool pass=hits>0;
#else
    const bool pass=!armed;
#endif
    if(pass)o<<"PASS: the execute watch on image+"<<hex(SelfTestRva)<<" (the frame loop's return) fired "<<hits<<" times, first on thread "<<tid;
    else if(armed)o<<"waiting: no hit yet";
    else o<<"FAIL: no hit at image+"<<hex(SelfTestRva)<<" before it ended ("<<ended<<"): execute watches did not fire";
    return o.str();
}
void Controller::publish(){
    Desired d;d.generation=d_.generation+1;
    for(unsigned i=0;i<Slots;++i)if(m_[i].armed){d.dr[i]=m_[i].address;d.dr7|=dr7Bits(i,m_[i].len,m_[i].type);}
    d_=d;
}
bool Controller::any() const{for(const auto& m:m_)if(m.armed)return true;return false;}
Controller::Armed Controller::arm(const Arm& a,uint64_t address,uint64_t value,uint64_t now,const std::string& label){
    Armed r;
    if(auto why=check(address,a.len,a.type);!why.empty()){r.why=why;return r;}
#ifndef MUTANT_WRITEWATCH_DUP
    for(unsigned i=0;i<Slots;++i)if(m_[i].armed&&m_[i].address==address&&m_[i].type==a.type){r.why="already watched in slot "+std::to_string(i);return r;}
#endif
    std::optional<unsigned> slot;
#ifndef MUTANT_WRITEWATCH_ORDER
    for(unsigned i=0;i<Slots&&!slot;++i)if(!m_[i].used||m_[i].run!=run_)slot=i;
#else
    for(unsigned i=0;i<Slots&&!slot;++i)if(!m_[i].used)slot=i;
#endif
    for(unsigned i=0;i<Slots&&!slot;++i)if(!m_[i].armed)slot=i;
#ifdef MUTANT_WRITEWATCH_SLOTS
    if(!slot)slot=0;
#endif
    if(!slot){r.why="all four debug registers are in use (watch off SLOT)";return r;}
    Meta& m=m_[*slot];m=Meta{};m.used=m.armed=true;m.selftest=a.selftest;m.run=run_;m.address=address;m.len=a.len;m.type=a.type;m.limit=a.hits;
    m.until=now+uint64_t(a.secs)*1000;m.label=label;
    t_.open(*slot,address,a.len,a.type,a.hits,value);
    publish();r.slot=slot;return r;
}
std::vector<unsigned> Controller::off(std::optional<unsigned> slot){
    std::vector<unsigned> v;
    for(unsigned i=0;i<Slots;++i)if(m_[i].armed&&(!slot||*slot==i)){t_.close(i);m_[i].armed=false;m_[i].ended="off";v.push_back(i);}
#ifndef MUTANT_WRITEWATCH_CLEAR
    if(!v.empty())publish();
#endif
    if(!slot)++run_;   // the run is over: its slots' hits are not chained from any more
    return v;
}
std::vector<std::pair<unsigned,std::string>> Controller::expire(uint64_t now){
    std::vector<std::pair<unsigned,std::string>> v;
    for(unsigned i=0;i<Slots;++i){if(!m_[i].armed)continue;std::string why;
#ifndef MUTANT_WRITEWATCH_TIMEOUT
        if(now>=m_[i].until)why="timeout";
#endif
#ifndef MUTANT_WRITEWATCH_HITS
        if(why.empty()&&m_[i].limit&&t_.hits(i)>=m_[i].limit)why="hits";
#endif
        if(why.empty())continue;
        t_.close(i);m_[i].armed=false;m_[i].ended=why;v.push_back({i,why});}
    if(!v.empty())publish();
    return v;
}
std::vector<std::string> Controller::fresh(const Format& f,unsigned max){
    std::vector<std::string> out;
    for(unsigned i=0;i<Slots;++i){if(!m_[i].used)continue;
        Copy c;if(!t_.copy(i,c))continue;
        for(unsigned k=0;k<c.rows&&k<MaxRows;++k){if(c.row[k].told)continue;
#ifndef MUTANT_WRITEWATCH_RATE
            if(out.size()>=max)return out;
#endif
            if(!t_.tell(i,k))break;
            out.push_back(rowLine(i,k,c.row[k],m_[i].type,m_[i].len,f,true));}}
    return out;
}
std::vector<std::string> Controller::report(std::optional<unsigned> slot,const Format& f) const{
    std::vector<std::string> out;
    for(unsigned i=0;i<Slots;++i){if(slot&&*slot!=i)continue;const Meta& m=m_[i];
        if(!m.used){if(slot)out.push_back("WATCH slot "+std::to_string(i)+" never armed");continue;}
        Copy c;if(!t_.copy(i,c)){out.push_back("WATCH slot "+std::to_string(i)+" busy: watchreport again");continue;}
        std::ostringstream o;o<<"WATCH slot "<<i<<" "<<hex(m.address)<<" ("<<m.label<<") len "<<m.len<<" "<<typeName(m.type)
            <<" hits "<<c.hits<<" rows "<<c.rows<<" overflow "<<c.overflow<<" busy "<<c.busy<<" late "<<c.late<<" "<<(m.armed?"armed":"cleared ("+m.ended+")");
        out.push_back(o.str());
        std::vector<unsigned> order;for(unsigned k=0;k<c.rows&&k<MaxRows;++k)order.push_back(k);
        std::stable_sort(order.begin(),order.end(),[&](unsigned a,unsigned b){return c.row[a].count>c.row[b].count;});
        for(auto k:order)out.push_back(rowLine(i,k,c.row[k],m.type,m.len,f,false));
        if(m.selftest)out.push_back(selftestVerdict(i,c.hits,m.armed,c.rows?c.row[0].tid:0,m.ended));}
    if(out.empty())out.push_back("WATCH report: nothing watched yet");
    return out;
}
std::vector<std::string> Controller::list(uint64_t now,const EngineStatus& e) const{
    std::vector<std::string> out;
    for(unsigned i=0;i<Slots;++i){const Meta& m=m_[i];std::ostringstream o;o<<"WATCH list slot "<<i<<" ";
        if(!m.used){o<<"free";out.push_back(o.str());continue;}
        o<<(m.armed?"armed":"cleared ("+m.ended+")")<<" "<<hex(m.address)<<" ("<<m.label<<") len "<<m.len<<" "<<typeName(m.type)
         <<" hits "<<t_.hits(i)<<"/"<<m.limit;
        if(m.armed)o<<" left "<<(m.until>now?(m.until-now+999)/1000:0)<<" s";
        out.push_back(o.str());}
    std::ostringstream o;o<<"WATCH list engine "<<(e.running?"running":"stopped")<<" generation "<<e.applied<<"/"<<d_.generation
        <<" threads "<<e.threads<<" failed "<<e.failed<<" foreign "<<e.foreign<<" new threads armed "<<e.added<<" (swept every "<<SweepMs<<" ms)";
    out.push_back(o.str());
    return out;
}
std::optional<uint64_t> Controller::reg(unsigned slot,unsigned r,std::string* why) const{
    auto no=[&](const std::string& w)->std::optional<uint64_t>{if(why)*why=w;return std::nullopt;};
    if(slot>=Slots||r>=Regs)return no("no such slot or register");
    const std::string name="slot "+std::to_string(slot);
    if(!m_[slot].used)return no(name+" was never armed");
#ifndef MUTANT_WRITEWATCH_STALE
    if(m_[slot].run!=run_)return no(name+" was armed before the last `watch off`: arm its watch again in this run");
#endif
    Copy c;if(!t_.copy(slot,c))return no(name+" is busy: try again");
    if(!c.rows)return no(name+" ("+m_[slot].label+") has no hit yet");
    return c.row[0].regs[r];
}

// ---- sweeps -------------------------------------------------------------------------------------------------------
std::vector<Sweep::Todo> Sweep::plan(const std::vector<uint32_t>& tids,uint64_t generation){
    // Exited threads forgotten.
    set_.erase(std::remove_if(set_.begin(),set_.end(),[&](const auto& e){return std::find(tids.begin(),tids.end(),e.first)==tids.end();}),set_.end());
    std::vector<Todo> v;
    for(auto t:tids){auto e=std::find_if(set_.begin(),set_.end(),[&](const auto& x){return x.first==t;});
        if(e==set_.end()){v.push_back({t,0,true});continue;}
#ifndef MUTANT_WRITEWATCH_SWEEP
        if(e->second.generation!=generation)v.push_back({t,e->second.dr7,false});
#endif
    }
    return v;
}
void Sweep::done(uint32_t tid,uint64_t dr7,uint64_t generation){
    for(auto& e:set_)if(e.first==tid){e.second={dr7,generation};return;}
    set_.push_back({tid,{dr7,generation}});
}
bool Sweep::settled(uint64_t generation) const{
#ifndef MUTANT_WRITEWATCH_SETTLED
    for(const auto& e:set_)if(e.second.generation!=generation)return false;
#else
    (void)generation;
#endif
    return true;
}

// ---- gazers -------------------------------------------------------------------------------------------------------
std::vector<Gazer> gazers(const discovery::Sampler& s,const std::array<double,3>& porter,bool hunting){
    namespace bt=mod::btareas;
    std::vector<Gazer> v;
    auto rd=[&](uint64_t at,auto& x){return s.read(at,&x,sizeof x);};
    uint64_t M=0,array=0;int32_t n=0;
    if(!rd(s.base+game::GameActorManager::Slot,M)||!M||!rd(M+game::GameActorManager::UnitCount,n)||n<=0||n>512||!rd(M+game::GameActorManager::Units,array)||!array)return v;
    for(int32_t i=0;i<n;++i){uint64_t u=0,vt=0,actors=0;uint32_t pool=0;
        if(!rd(array+8*uint64_t(i),u)||!u||!rd(u,vt)||vt!=s.base+bt::GazerUnitVtable||!rd(u+bt::UnitPool,pool)||!rd(u+bt::UnitActors,actors)||!actors)continue;
        for(uint32_t j=0;j<pool&&j<1024;++j){uint64_t a=0;uint8_t live=0;uint32_t state=0;std::array<double,3> at{};
            if(!rd(actors+8*uint64_t(j),a)||!a||!rd(a+bt::ActorLive,live)||!live||!rd(a+bt::GazerState,state)||!rd(a+bt::ActorPos,at))continue;
#ifndef MUTANT_WRITEWATCH_GAZER_STATE
            if((state==bt::GazerHunting)!=hunting)continue;
#endif
            if(!std::isfinite(at[0])||!std::isfinite(at[1]))continue;
            v.push_back({a,state,std::hypot(at[0]-porter[0],at[1]-porter[1])});}}
    std::stable_sort(v.begin(),v.end(),[](const Gazer& a,const Gazer& b){return a.distance<b.distance;});
    return v;
}

// ---- the engine ---------------------------------------------------------------------------------------------------
bool readsValue(Type t){
#ifdef MUTANT_WRITEWATCH_RW_READ
    return t!=Type::Execute;
#else
    return t==Type::Write;
#endif
}

namespace engine {
namespace {Table g_table;}
Table& table(){return g_table;}
#if defined(_WIN32) && !defined(COOP_RELEASE)
namespace {
std::atomic<unsigned> g_ours{0};          // slots armed since the handler went in (whose DR6 bits are ours)
std::mutex g_life;                        // g_wanted, the handler and the worker's start and end
Desired g_wanted;
HANDLE g_thread=nullptr,g_wake=nullptr;PVOID g_veh=nullptr;
std::atomic<uint64_t> st_applied{0};std::atomic<unsigned> st_threads{0},st_failed{0},st_foreign{0},st_added{0};std::atomic<bool> st_running{false};

uint64_t readValue(uint64_t at,unsigned len){
    switch(len){
    case 1:return *reinterpret_cast<volatile uint8_t*>(at);
    case 2:return *reinterpret_cast<volatile uint16_t*>(at);
    case 4:return *reinterpret_cast<volatile uint32_t*>(at);
    default:return *reinterpret_cast<volatile uint64_t*>(at);}
}
// The hit's own frames: from its context, with the image's unwind data; a frame without it is a leaf (its return
// address on top of the stack). Within this thread's stack bounds only.
uint8_t unwind(const CONTEXT& from,uint64_t* out){
    alignas(16) CONTEXT c=from;
    const uint64_t high=__readgsqword(0x08),low=__readgsqword(0x10);
    uint8_t n=0;
    while(n<Depth){
        const uint64_t pc=c.Rip;if(!pc)break;out[n++]=pc;
        DWORD64 image=0;auto* fn=RtlLookupFunctionEntry(pc,&image,nullptr);
        if(fn){PVOID data=nullptr;DWORD64 frame=0;RtlVirtualUnwind(UNW_FLAG_NHANDLER,image,pc,fn,&c,&data,&frame,nullptr);}
        else{if(c.Rsp<low||c.Rsp+8>high)break;c.Rip=*reinterpret_cast<const uint64_t*>(c.Rsp);c.Rsp+=8;}
        if(c.Rsp<low||c.Rsp>=high)break;}
    return n;
}
LONG CALLBACK onStep(EXCEPTION_POINTERS* e){
    if(e->ExceptionRecord->ExceptionCode!=EXCEPTION_SINGLE_STEP)return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT* c=e->ContextRecord;
    const unsigned hit=slotsHit(c->Dr6,g_ours.load(std::memory_order_acquire));
    if(!hit)return EXCEPTION_CONTINUE_SEARCH;
    std::array<Took,Slots> took{};std::array<Type,Slots> type{};
    Hit h;h.tid=GetCurrentThreadId();h.rip=c->Rip;
    const uint64_t regs[Regs]={c->Rax,c->Rbx,c->Rcx,c->Rdx,c->Rsi,c->Rdi,c->R8,c->R9};std::memcpy(h.regs,regs,sizeof h.regs);
    h.depth=unwind(*c,h.stack);
    for(unsigned i=0;i<Slots;++i){if(!(hit&(1u<<i)))continue;
        const View v=g_table.view(i);type[i]=v.type;
        if(!v.active){took[i]=Took::Idle;continue;}
        // A data breakpoint traps after the access: the value now is the value written (or read).
        h.value=v.type==Type::Execute?c->Rcx:readsValue(v.type)?readValue(v.address,v.len):0;   // rw: unread (0)
        took[i]=g_table.record(i,h);}
    const Resume r=resume(c->Dr7,c->Dr6,c->EFlags,hit,took,type);
    c->Dr7=r.dr7;c->Dr6=r.dr6;c->EFlags=DWORD(r.eflags);
    return EXCEPTION_CONTINUE_EXECUTION;
}
std::vector<uint32_t> threads(DWORD pid,DWORD self){
    std::vector<uint32_t> v;v.reserve(512);
    HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);if(snap==INVALID_HANDLE_VALUE)return v;
    THREADENTRY32 te{};te.dwSize=sizeof te;
    if(Thread32First(snap,&te))do{if(te.th32OwnerProcessID==pid&&te.th32ThreadID!=self)v.push_back(te.th32ThreadID);}while(Thread32Next(snap,&te));
    CloseHandle(snap);return v;
}
// One thread: suspended, its debug registers merged with the wanted ones, resumed. Nothing allocates or locks between
// the suspend and the resume (the thread may hold the heap's lock).
bool setThread(uint32_t tid,const Desired& d,uint64_t last,uint64_t& now,unsigned& foreign){
    HANDLE h=OpenThread(THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_SET_CONTEXT,FALSE,tid);if(!h)return false;
    bool ok=false;
    if(SuspendThread(h)!=DWORD(-1)){
        alignas(16) CONTEXT c{};c.ContextFlags=CONTEXT_DEBUG_REGISTERS;
        if(GetThreadContext(h,&c)){
            const Merge m=merge(c.Dr7,last,d.dr7);foreign=m.foreign;
            DWORD64* dr[Slots]={&c.Dr0,&c.Dr1,&c.Dr2,&c.Dr3};bool change=m.dr7!=c.Dr7;
            for(unsigned i=0;i<Slots;++i)if(m.write&(1u<<i)&&*dr[i]!=d.dr[i]){*dr[i]=d.dr[i];change=true;}
            c.Dr7=m.dr7;c.ContextFlags=CONTEXT_DEBUG_REGISTERS;
            ok=!change||SetThreadContext(h,&c);now=m.dr7;}
        ResumeThread(h);}
    CloseHandle(h);return ok;
}
DWORD WINAPI worker(void*){
    const DWORD self=GetCurrentThreadId(),pid=GetCurrentProcessId();
    Sweep sweep;uint64_t first=~uint64_t(0);
    for(;;){
        WaitForSingleObject(g_wake,DWORD(SweepMs));
        Desired d;{std::lock_guard<std::mutex> g(g_life);d=g_wanted;}
        const bool renewed=d.generation!=first;first=d.generation;
        const auto todo=sweep.plan(threads(pid,self),d.generation);
        unsigned failed=0,foreign=0,added=0;
        for(const auto& t:todo){uint64_t now=0;unsigned f=0;
            if(setThread(t.tid,d,t.last,now,f)){sweep.done(t.tid,now,d.generation);if(f)++foreign;if(t.fresh&&!renewed)++added;}else ++failed;}
        st_threads.store(unsigned(sweep.size()));st_failed.store(failed);
        if(renewed){st_foreign.store(foreign);st_added.store(0);}else{st_foreign.fetch_add(foreign);st_added.fetch_add(added);}
        if(sweep.settled(d.generation))st_applied.store(d.generation);
        if(d.dr7||!sweep.settled(d.generation))continue;
        // Every thread cleared: a moment for an exception already on its way to the handler, then the handler goes.
        Sleep(DWORD(GraceMs));
        std::lock_guard<std::mutex> g(g_life);
        if(g_wanted.generation!=d.generation)continue;
        if(g_veh)RemoveVectoredExceptionHandler(g_veh);
        g_veh=nullptr;g_ours.store(0);CloseHandle(g_thread);g_thread=nullptr;st_running.store(false);
        return 0;}
}
}
bool available(std::string& why){why.clear();return true;}
void want(const Desired& d){
    std::lock_guard<std::mutex> g(g_life);
    g_wanted=d;
    unsigned ours=0;for(unsigned i=0;i<Slots;++i)if(d.dr7&enableBits(i))ours|=1u<<i;
    g_ours.fetch_or(ours);
    if(!g_wake)g_wake=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    if(d.dr7&&!g_thread&&g_wake){
        if(!g_veh)g_veh=AddVectoredExceptionHandler(1,onStep);
        g_thread=CreateThread(nullptr,0,worker,nullptr,0,nullptr);
        st_running.store(g_thread!=nullptr);}
    if(g_wake)SetEvent(g_wake);
}
EngineStatus status(){
    EngineStatus s;s.applied=st_applied.load();s.threads=st_threads.load();s.failed=st_failed.load();s.foreign=st_foreign.load();
    s.added=st_added.load();s.running=st_running.load();return s;
}
void shutdown(){
    HANDLE h=nullptr;
    {std::lock_guard<std::mutex> g(g_life);
        Desired d;d.generation=g_wanted.generation+1;g_wanted=d;
        if(g_thread)DuplicateHandle(GetCurrentProcess(),g_thread,GetCurrentProcess(),&h,SYNCHRONIZE,FALSE,0);
        if(g_wake)SetEvent(g_wake);}
    if(h){WaitForSingleObject(h,10000);CloseHandle(h);}
    std::lock_guard<std::mutex> g(g_life);
    // Normally the worker removed it; if it did not end in time the handler goes anyway: this module is unloading.
    if(g_veh){RemoveVectoredExceptionHandler(g_veh);g_veh=nullptr;}
}
std::string module(uint64_t at){
    HMODULE m=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(at),&m)||!m)return "";
    char path[MAX_PATH]{};if(!GetModuleFileNameA(m,path,MAX_PATH))return "";
    const char* name=std::strrchr(path,'\\');name=name?name+1:path;
    return std::string(name)+"+"+hex(at-reinterpret_cast<uint64_t>(m));
}
#else
bool available(std::string& why){
#ifdef COOP_RELEASE
    why="not in a release build";
#else
    why="hardware watches need the Windows build";
#endif
    return false;}
void want(const Desired&){}
EngineStatus status(){return {};}
void shutdown(){}
std::string module(uint64_t){return "";}
#endif
}
}
