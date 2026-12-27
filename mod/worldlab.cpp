#include "worldlab.h"
#include "image.h"
#include "../common/hash.h"
#include "recprobe.h"
#include "worldgen.h"
#include "worldpost.h"
#include <set>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <locale>
#include <sstream>
#include <vector>
namespace mod::worldlab {
namespace rp=mod::recprobe;
const codepins::Table& fitCode(){
    // 0x2cd22c0: mov eax,0x1e9d8; call __chkstk; sub rsp,rax; mov rax,[cookie]. The probe and the cookie are at other places in
    // the Xbox build; the rest is the same (checked by reading both: the callee takes the same two arguments).
    static const codepins::Table t{
#ifndef MUTANT_WORLDLAB_FIT_STEAM_DISP
        {"fit test",FitRva,{0xb8,0xd8,0xe9,0x01,0x00,0xe8,-1,-1,-1,-1,0x48,0x2b,0xe0,0x48,0x8b,0x05}}
#else
        {"fit test",FitRva,{0xb8,0xd8,0xe9,0x01,0x00,0xe8,0x56,0x10,0xe3,0x00,0x48,0x2b,0xe0,0x48,0x8b,0x05}}
#endif
    };
    return t;}
namespace {
constexpr unsigned Stride=rp::RecordSize,Max=rp::MaxIndex,Chunk=16,Records=0x20;
constexpr uint64_t UserLimit=0x0000800000000000ULL;
template<class T> T at(const uint8_t* r,unsigned o){T v;std::memcpy(&v,r+o,sizeof v);return v;}
std::vector<std::string> split(const std::string& s){std::istringstream in(s);std::vector<std::string> w;for(std::string t;in>>t;)w.push_back(t);return w;}
bool number(const std::string& s,double lo,double hi,double& out){
    if(s.empty()||s.size()>24)return false;
    std::istringstream in(s);in.imbue(std::locale::classic());double d=0;char extra=0;
    if(!(in>>d)||(in>>extra)||!std::isfinite(d)||d<lo||d>hi)return false;
    out=d;return true;}
bool whole(const std::string& s,unsigned limit,unsigned& out){
    if(s.empty()||s.size()>10||s.find_first_not_of("0123456789")!=std::string::npos)return false;
    const unsigned long long v=std::stoull(s);if(v>=limit)return false;out=unsigned(v);return true;}
std::ostringstream stream(){std::ostringstream o;o.imbue(std::locale::classic());return o;}
uint64_t fnv(const std::vector<std::string>& lines){
    uint64_t h=common::Fnv64ShortBasis;
    for(const auto& l:lines)h=common::fnv1a64(l+'\xff',h);
    return h;}
std::string hex64(uint64_t v){std::ostringstream o;o<<std::hex<<std::setw(16)<<std::setfill('0')<<v;return o.str();}
bool managerOk(const discovery::Sampler& s,uint64_t manager,uint64_t vtable){
    uint64_t v=0;
    return manager&&manager<UserLimit&&manager<=UINT64_MAX-Records-uint64_t(Stride)*Max&&s.read(manager,&v,8)&&v==vtable;}
// Every record's bytes, in chunks of Chunk (one copy each); a failed chunk is retried record by record. fn(index, 0x240 bytes);
// returns the indexes that could not be read.
std::vector<unsigned> scan(const discovery::Sampler& s,uint64_t manager,const std::function<void(unsigned,const uint8_t*)>& fn){
    std::vector<unsigned> bad;std::vector<uint8_t> chunk(size_t(Stride)*Chunk);
    for(unsigned first=0;first<Max;first+=Chunk){
        const unsigned n=std::min(Chunk,Max-first);const uint64_t from=manager+Records+uint64_t(Stride)*first;
        if(s.readOnce(from,chunk.data(),size_t(Stride)*n)){for(unsigned k=0;k<n;++k)fn(first+k,chunk.data()+size_t(Stride)*k);continue;}
        for(unsigned k=0;k<n;++k){
            if(s.readOnce(from+uint64_t(Stride)*k,chunk.data(),Stride))fn(first+k,chunk.data());else bad.push_back(first+k);}
    }
    return bad;}
bool inUse(const uint8_t* r){return at<uint64_t>(r,0x28)!=0||r[0x21]!=0;}
}
const char* refusal(bool puppetProbe,bool release){
#ifndef MUTANT_WORLDLAB_RELEASE
    if(release)return "refused in a release build (lab only)";
#endif
    if(!puppetProbe)return "needs puppet_probe (the lab's command files)";
    return "";}

std::optional<Command> parse(const std::string& text,const std::string& stamp){
    const auto w=split(text);
    if(stamp.empty()||w.size()<3||w[0]!="wcargo"
#ifndef MUTANT_WORLDLAB_STAMP
       ||w.back()!=stamp
#endif
    )return std::nullopt;
    Command c;
    if(w[1]=="census"){
        c.verb=Command::Verb::Census;
        if(w[2]=="find"){
            if(w.size()!=5)return std::nullopt;
            const auto g=rp::parseGuid(w[3]);if(!g)return std::nullopt;
            c.mode=Command::Mode::Find;c.guid=*g;return c;}
        if(w[2]=="guid")c.mode=Command::Mode::Guid;else if(w[2]=="used")c.mode=Command::Mode::Used;else return std::nullopt;
        if(w.size()==4)return c;
        double r=0;
        if(w.size()==6&&w[3]=="near"&&number(w[4],0,1e7,r)){c.radius=r;return c;}
        if(w.size()==9&&w[3]=="at"&&number(w[4],0,1e7,r)){
            std::array<double,3> p{};
            for(int k=0;k<3;++k)if(!number(w[5+k],-1e7,1e7,p[k]))return std::nullopt;
            c.radius=r;c.centre=p;return c;}
        return std::nullopt;}
    if(w[1]=="mule"){
        c.verb=Command::Verb::Mule;c.radius=150;
        if(w.size()==3)return c;
        double r=0;if(w.size()==5&&w[2]=="near"&&number(w[3],0,1e7,r)){c.radius=r;return c;}
        return std::nullopt;}
    // wcargo mulefix UUID HASH [AMOUNT] STAMP: AMOUNT (0 < a <= 1e6) stands for the ledger's amount, so a live check can see it written.
    if(w[1]=="mulefix"&&(w.size()==5||w.size()==6)){
        c.verb=Command::Verb::MuleFix;
        const auto& u=w[2];
        if(u.size()!=32||u.find_first_not_of("0123456789abcdef")!=std::string::npos)return std::nullopt;
        const auto& h=w[3];const bool hex=h.size()>2&&h[0]=='0'&&(h[1]=='x'||h[1]=='X');
        const auto digits=hex?h.substr(2):h;
        if(digits.empty()||digits.size()>(hex?8u:10u)||digits.find_first_not_of(hex?"0123456789abcdefABCDEF":"0123456789")!=std::string::npos)return std::nullopt;
        const auto v=std::stoull(digits,nullptr,hex?16:10);
#ifndef MUTANT_WORLDLAB_MULEFIX_ZERO
        if(!v||v>0xffffffffull)return std::nullopt;
#else
        if(v>0xffffffffull)return std::nullopt;
#endif
        if(w.size()==6){double a=0;if(!number(w[4],0,1e6,a)||!(a>0))return std::nullopt;c.amount=a;}
        c.uuid=u;c.hash=uint32_t(v);return c;}
    if(w[1]=="posts"){
        c.verb=Command::Verb::Posts;
        if(w.size()==3)return c;
        double r=0;if(w.size()==5&&w[2]=="near"&&number(w[3],0,1e7,r)){c.radius=r;return c;}
        return std::nullopt;}
    if(w[1]=="lockers"){
        c.verb=Command::Verb::Lockers;
        if(w.size()==3)return c;
        double r=0;if(w.size()==5&&w[2]=="near"&&number(w[3],0,1e7,r)){c.radius=r;return c;}
        return std::nullopt;}
    if(w[1]=="body"&&w.size()==3){c.verb=Command::Verb::Body;return c;}
    if(w[1]=="into"&&w.size()==6){
        unsigned id=0;c.verb=Command::Verb::Into;
        if(!whole(w[2],Max,c.index)||(w[3]!="sam"&&(!whole(w[3],0xffffffffu,id)||!id))||!whole(w[4],256,c.slot))return std::nullopt;
        c.construction=id;return c;}
    if(w[1]=="crystals"){
        c.verb=Command::Verb::Crystals;
        if(w.size()==3)return c;
        double r=0;if(w.size()==5&&w[2]=="near"&&number(w[3],0,1e7,r)){c.radius=r;return c;}
        return std::nullopt;}
    if(w[1]=="gen"){
        c.verb=Command::Verb::Gen;
        if(w.size()==3)return c;
        if(w.size()==4&&w[2]=="all"){c.all=true;return c;}
        return std::nullopt;}
    if(w[1]=="counter"&&w.size()==3){c.verb=Command::Verb::Counter;return c;}
    if(w[1]=="tag"&&w.size()==5){
        c.verb=Command::Verb::Tag;
        const auto g=rp::parseGuid(w[3]);
        if(!whole(w[2],Max,c.index)||!g
#ifndef MUTANT_WORLDLAB_ALLZERO
           ||rp::guidNull(g->data())
#endif
        )return std::nullopt;   // an all-zero GUID is untag's
        c.guid=*g;return c;}
    if(w[1]=="gather"&&w.size()==5){
        c.verb=Command::Verb::Gather;
        const auto g=rp::parseGuid(w[2]);
        if(!g||rp::guidNull(g->data())||!whole(w[3],Max,c.index))return std::nullopt;
        c.guid=*g;return c;}
    if(w[1]=="postcheck"&&w.size()==4){
        c.verb=Command::Verb::PostCheck;
        if(!whole(w[2],Max,c.index))return std::nullopt;
        return c;}
    if(w[1]=="take"&&w.size()==4){
        c.verb=Command::Verb::Take;
        if(!whole(w[2],Max,c.index))return std::nullopt;
        return c;}
    if(w[1]=="untag"&&w.size()==4){c.verb=Command::Verb::Untag;if(!whole(w[2],Max,c.index))return std::nullopt;return c;}
    return std::nullopt;}

void mules(const discovery::Sampler& s,uint64_t manager,uint64_t vtable,const Command& c,
           const std::optional<std::array<double,3>>& porter,const std::vector<mulecargo::Mule>& ms,const Log& log){
    if(!porter){log("WCARGO refused: porter unknown\n");return;}
    if(!managerOk(s,manager,vtable)){log("WCARGO refused: cargo manager unreadable\n");return;}
    auto rs=cargo::readRecords(s,manager,vtable,cargo::MaxRecords);
    unsigned shown=0;
    for(auto& m:ms){double d=0;for(int k=0;k<3;++k)d+=std::pow(m.actor.position[k]-(*porter)[k],2);
        if(d>std::pow(c.radius.value_or(150),2))continue;
        uint64_t e58=0;const bool haveE58=s.readOnce(m.actor.address+0xe58,&e58,8);
        // What the MULE is doing (muleengage.h): its phase (+0x110, 5 alert), the target's actor id (+0x374), its life state (+0xea0)
        // and the actor flags (+0xea4: bit 1 temporary baggage). `?` when unreadable.
        int32_t phase=0,life=0;uint32_t target=0,flags=0;
        const bool havePhase=s.readOnce(m.actor.address+0x110,&phase,4),haveTarget=s.readOnce(m.actor.address+0x374,&target,4),
                   haveLife=s.readOnce(m.actor.address+game::DSMuleGameActor::LifeState,&life,4),haveFlags=s.readOnce(m.actor.address+game::DSMuleGameActor::LifeFlags,&flags,4);
        auto o=stream();o<<"WCARGO row=mule uuid="<<mulecargo::uuid(m.actor.uuid)<<std::hex<<" actor=0x"<<m.actor.address<<" id=0x"<<m.carrier<<" name=0x"<<m.name
            <<" e58="<<(haveE58?"0x":"unreadable")<<(haveE58?e58:0)<<" carrierPtr=0x"<<m.carrierPtr<<std::dec
            <<" at="<<m.actor.position[0]<<","<<m.actor.position[1]<<","<<m.actor.position[2];
        if(havePhase)o<<" phase="<<phase;else o<<" phase=?";
        if(haveTarget)o<<" target=0x"<<std::hex<<target<<std::dec;else o<<" target=?";
        if(haveLife)o<<" life="<<life;else o<<" life=?";
        if(haveFlags)o<<" flags=0x"<<std::hex<<flags<<std::dec;else o<<" flags=?";
        log(o.str()+"\n");++shown;
        for(auto& r:rs){bool carried=r.carrier==8&&cargo::location(r)==2&&mulecargo::carriedBy(r,m,ms);double n=0;for(int k=0;k<3;++k)n+=std::pow(r.position[k]-m.actor.position[k],2);
            if(!carried&&!(r.type==16&&cargo::location(r)==1&&n<=9))continue;
            auto l=stream();l<<"WCARGO row=mulecargo uuid="<<mulecargo::uuid(m.actor.uuid)<<" i="<<r.index<<" cat="<<unsigned(r.type)<<" carrier="<<unsigned(r.carrier)<<std::hex
                <<" handle=0x"<<r.slot<<" hash=0x"<<r.hash<<" fc=0x"<<r.originName<<std::dec<<" nearby="<<(!carried);log(l.str()+"\n");}}
    log("WCARGO row=end mules="+std::to_string(shown)+"\n");
}

// ---- posts ----
void posts(const discovery::Sampler& s,uint64_t manager,uint64_t vtable,const Command& c,
           const std::optional<std::array<double,3>>& porter,const Log& log){
    if(c.radius&&!porter){log("WCARGO refused: porter unknown\n");return;}
    if(!managerOk(s,manager,vtable)){log("WCARGO row=end posts unavailable: cargo manager unreadable or different\n");return;}
    auto rs=cargo::readRecords(s,manager,vtable,cargo::MaxRecords);
    {std::string genWhy;auto origins=mod::worldgen::read(s,&genWhy);if(!origins.empty())mod::worldgen::annotate(rs,origins);}
    std::string why;const size_t named=mod::worldpost::annotate(s,rs,&why);
    auto family=[](const cargo::Record& r){
        if(r.mission)return 'u';
        if(!rp::guidNull(r.origin.data()))return 'w';
        if(r.generator)return 'g';
        if(r.type==4||r.type==5||r.type==16)return 'm';
        return '-';};
    size_t shown=0,count=0;bool truncated=false;
    for(auto& r:rs){
        if(r.carrier!=mod::worldpost::CarrierMulePost)continue;
        ++count;
        std::optional<double> d;
        if(c.radius&&porter){
            double sum=0;for(int k=0;k<3;++k){const double v=r.position[k]-(*porter)[k];sum+=v*v;}
            d=std::sqrt(sum);
#ifndef MUTANT_WORLDLAB_POST_RADIUS
            if(!std::isfinite(*d)||*d>*c.radius)continue;
#endif
        }
        if(shown>=MaxRows){truncated=true;continue;}
        ++shown;
        auto o=stream();
        o<<"WCARGO row=post i="<<r.index<<" construction=";if(r.postConstruction)o<<r.postConstruction;else o<<"?";
        o<<" slot=";if(r.postSlot)o<<unsigned(r.postSlot);else o<<"?";
        o<<std::hex<<" cid=0x"<<r.carrierId<<" handle=0x"<<r.slot<<" hash=0x"<<r.hash<<std::dec
         <<" family="<<family(r)<<" cat="<<unsigned(r.type)<<" loc="<<unsigned(cargo::location(r))
         <<" guid="<<rp::guidText(r.origin.data())<<std::fixed<<std::setprecision(3)
         <<" at="<<r.position[0]<<","<<r.position[1]<<","<<r.position[2];
        if(d)o<<std::setprecision(1)<<" d="<<*d;
        o<<"\n";log(o.str());}
    auto o=stream();
    o<<"WCARGO row=end posts="<<count<<" shown="<<shown<<" named="<<named<<" truncated="<<(truncated?1:0);
    if(!why.empty())o<<" construction_manager=unreadable";else o<<" construction_manager=read";
    if(c.radius)o<<" radius="<<*c.radius<<" centre="<<std::fixed<<std::setprecision(1)<<(*porter)[0]<<","<<(*porter)[1]<<","<<(*porter)[2];
    o<<"\n";log(o.str());}

// ---- lockers ----
void lockers(const discovery::Sampler& s,uint64_t manager,uint64_t vtable,const Command& c,
             const std::optional<std::array<double,3>>& porter,const Log& log){
    if(c.radius&&!porter){log("WCARGO refused: porter unknown\n");return;}
    if(!managerOk(s,manager,vtable)){log("WCARGO row=end lockers unavailable: cargo manager unreadable or different\n");return;}
    std::string why;const auto all=mod::worldpost::points(s,&why,mod::worldpost::CarrierTerminal);
    const auto rs=cargo::readRecords(s,manager,vtable,cargo::MaxRecords);
    size_t shown=0,stored=0,lost=0;std::set<uint64_t> known;for(auto& p:all)known.insert(p.carrier);
    auto carrierOf=[&](const cargo::Record& r){uint64_t at=0;return r.carrierSlot&&s.read(r.carrierSlot+game::DSBaggage2CarrierSlot::Carrier,&at,8)?at:uint64_t(0);};
    for(auto& r:rs)if(r.carrier==mod::worldpost::CarrierTerminal&&!known.count(carrierOf(r)))++lost;
    for(auto& p:all){
        double d=-1;if(porter){d=0;for(size_t k=0;k<3;++k)d+=(p.at[k]-(*porter)[k])*(p.at[k]-(*porter)[k]);d=std::sqrt(d);}
        if(c.radius&&d>*c.radius)continue;
        size_t here=0;for(auto& r:rs)if(r.carrier==mod::worldpost::CarrierTerminal&&carrierOf(r)==p.carrier)++here;
        auto o=stream();o<<"WCARGO row=terminal construction="<<p.construction<<" slots=";
        const auto kinds=mod::worldpost::slotKinds(s,p.carrier);for(size_t i=0;i<kinds.size();++i)o<<(i?",":"")<<unsigned(kinds[i]);
        if(kinds.empty())o<<"?";
        o<<" records="<<here<<std::fixed<<std::setprecision(1)<<" at="<<p.at[0]<<","<<p.at[1]<<","<<p.at[2];if(d>=0)o<<" d="<<d;
        o<<"\n";log(o.str());++shown;
        for(auto& r:rs)if(r.carrier==mod::worldpost::CarrierTerminal&&carrierOf(r)==p.carrier){
            uint8_t kind=0;s.read(r.carrierSlot+game::DSBaggage2CarrierSlot::SlotType,&kind,1);
            auto l=stream();l<<"WCARGO row=stored i="<<r.index<<std::hex<<" handle=0x"<<r.slot<<" hash=0x"<<r.hash<<" cid=0x"<<r.carrierId<<std::dec<<" kind="<<unsigned(cargo::kind(r))
                <<" cat="<<unsigned(r.type)<<" construction="<<p.construction<<" slot="<<unsigned(kind)<<" amount="<<r.amount<<"\n";log(l.str());++stored;}}
    log("WCARGO row=end lockers="+std::to_string(all.size())+" shown="+std::to_string(shown)+" stored="+std::to_string(stored)+" elsewhere="+std::to_string(lost)+(why.empty()?"":" ("+why+")")+"\n");
}
void body(const discovery::Sampler& s,uint64_t manager,uint64_t vtable,uint64_t entity,const Log& log){
    if(!managerOk(s,manager,vtable)){log("WCARGO row=end body unavailable: cargo manager unreadable or different\n");return;}
    const auto sam=mod::worldpost::onSam(s,entity);if(!sam){log("WCARGO row=end body unavailable: Sam's carrier is not readable\n");return;}
    auto o=stream();o<<"WCARGO row=sam slots=";const auto kinds=mod::worldpost::slotKinds(s,sam->carrier);for(size_t i=0;i<kinds.size();++i)o<<(i?",":"")<<unsigned(kinds[i]);o<<"\n";log(o.str());
    size_t n=0;
    for(auto& r:cargo::readRecords(s,manager,vtable,cargo::MaxRecords))if(r.carrier==mod::worldpost::CarrierSam){
        auto l=stream();l<<"WCARGO row=worn i="<<r.index<<std::hex<<" handle=0x"<<r.slot<<" hash=0x"<<r.hash<<" mission=0x"<<r.mission<<std::dec<<" kind="<<unsigned(cargo::kind(r))
            <<" slot="<<unsigned(mod::worldpost::slotOf(s,r))<<" amount="<<r.amount<<" life="<<r.life[0]<<","<<r.life[1]<<"\n";log(l.str());++n;}
    log("WCARGO row=end body carried="+std::to_string(n)+"\n");
}
// ---- census ----
namespace {
struct Row {unsigned index=0;std::array<uint8_t,Stride> b{};};
std::string rowLine(const Row& r,unsigned n,std::optional<double> d){
    const uint8_t* b=r.b.data();auto o=stream();
    o<<"WCARGO row=rec i="<<r.index<<" guid="<<rp::guidText(b+rp::GuidOffset)<<" n="<<n<<std::hex<<" handle=0x"<<at<uint64_t>(b,0x18)
     <<std::dec<<" kind="<<unsigned(b[0x20])<<" loc="<<unsigned(b[0x21])<<" cat="<<unsigned(b[0x104])<<std::hex<<" hash=0x"<<at<uint32_t>(b,0xc8);
    uint64_t item=at<uint64_t>(b,0x28);(void)item;
    o<<std::dec<<std::fixed<<std::setprecision(3)<<" at="<<at<double>(b,0x38)<<","<<at<double>(b,0x40)<<","<<at<double>(b,0x48)
     <<std::hex<<" mission=0x"<<at<uint64_t>(b,0xb0)<<std::dec<<" unit="<<unsigned(b[0xdc])<<" unit2="<<unsigned(b[0xdd])
     <<" carrier="<<unsigned(b[0x80])<<std::hex<<" cid=0x"<<at<uint32_t>(b,0x84)<<" c4=0x"<<at<uint32_t>(b,0xc4)<<" o88=0x"<<at<uint32_t>(b,0x88)
     <<" f0=0x"<<at<uint32_t>(b,0xf0)<<" f4=0x"<<at<uint32_t>(b,0xf4)<<" fc=0x"<<at<uint32_t>(b,0xfc)<<" nm=0x"<<at<uint32_t>(b,0x23c);
    if(d)o<<std::dec<<std::fixed<<std::setprecision(1)<<" d="<<*d;
    o<<"\n";return o.str();}
}
void census(const discovery::Sampler& s,uint64_t manager,uint64_t vtable,const Command& c,const std::optional<std::array<double,3>>& porter,const Log& log){
    const char* mode=c.mode==Command::Mode::Find?"find":c.mode==Command::Mode::Used?"used":"guid";
    if(!managerOk(s,manager,vtable)){log("WCARGO row=end mode="+std::string(mode)+" unavailable: cargo manager unreadable or different\n");return;}
    std::optional<std::array<double,3>> centre=c.centre;
    if(c.radius&&!centre){
        if(!porter){log("WCARGO row=end mode="+std::string(mode)+" unavailable: porter position unreadable\n");return;}
        centre=porter;}
    std::vector<Row> used;
    const auto bad=scan(s,manager,[&](unsigned i,const uint8_t* b){
        if(!inUse(b))return;
        Row r;r.index=i;std::memcpy(r.b.data(),b,Stride);used.push_back(r);});
    std::map<std::string,unsigned> count;size_t withGuid=0;std::vector<std::string> a,b2;
    for(const auto& r:used){
        const uint8_t* g=r.b.data()+rp::GuidOffset;if(rp::guidNull(g))continue;
        ++withGuid;
#ifndef MUTANT_WORLDLAB_DUPS
        ++count[rp::guidText(g)];
#endif
        const std::string gt=rp::guidText(g);auto o=stream();o<<gt<<","<<at<uint32_t>(r.b.data(),0xc8);a.push_back(o.str());
        if(r.b[0x21]==1)o<<","<<std::llround(at<double>(r.b.data(),0x38)*100)<<","<<std::llround(at<double>(r.b.data(),0x40)*100)<<","<<std::llround(at<double>(r.b.data(),0x48)*100);
        else o<<",carried";
        b2.push_back(o.str());}
    std::sort(a.begin(),a.end());std::sort(b2.begin(),b2.end());
    size_t shown=0;bool truncated=false;
    for(const auto& r:used){
        const uint8_t* g=r.b.data()+rp::GuidOffset;const bool has=!rp::guidNull(g);
        if(c.mode!=Command::Mode::Used&&!has)continue;
        if(c.mode==Command::Mode::Find&&std::memcmp(g,c.guid.data(),16)!=0)continue;
        std::optional<double> d;
        if(centre){
            double sum=0;for(int k=0;k<3;++k){const double v=at<double>(r.b.data(),0x38+8*k)-(*centre)[k];sum+=v*v;}
            d=std::sqrt(sum);
#ifndef MUTANT_WORLDLAB_RADIUS
            if(!std::isfinite(*d)||*d>*c.radius)continue;
#endif
        }
        if(shown>=MaxRows){truncated=true;break;}
        ++shown;log(rowLine(r,has?count[rp::guidText(g)]:0,d));}
    size_t dups=0;for(const auto& [k,n]:count)if(n>1)++dups;
    auto o=stream();
    o<<"WCARGO row=end mode="<<mode<<" scanned="<<Max<<" used="<<used.size()<<" guid="<<withGuid<<" shown="<<shown<<" dup_guids="<<dups
     <<" unreadable="<<bad.size()<<" truncated="<<(truncated?1:0);
    if(c.radius)o<<" radius="<<*c.radius<<" centre="<<std::fixed<<std::setprecision(1)<<(*centre)[0]<<","<<(*centre)[1]<<","<<(*centre)[2];
    o<<" guid_hash_digest="<<hex64(fnv(a))<<" guid_place_digest="<<hex64(fnv(b2))<<"\n";
    log(o.str());}

// ---- generators ----
void generators(const discovery::Sampler& s,uint64_t cargoManager,uint64_t cargoVtable,const Command& c,const Log& log){
    const mod::ImageBase base=s.base;uint64_t mgr=0,slots=0,array=0;int32_t count=0;
    if(!s.read(base+GeneratorManagerRva,&mgr,8)||!mgr||mgr>=UserLimit){log("WCARGO row=end gen unavailable: generator manager unreadable\n");return;}
    if(!s.read(mgr+0x50,&count,4)||count<0||unsigned(count)>MaxSlots){log("WCARGO row=end gen unavailable: slot count unreadable or out of range\n");return;}
    if(!s.read(mgr+0x58,&slots,8)||(count&&(!slots||slots>=UserLimit||slots>UINT64_MAX-uint64_t(count)*0x20))){log("WCARGO row=end gen unavailable: slot table unreadable\n");return;}
    s.read(base+GeneratorArrayRva,&array,8);if(array>=UserLimit)array=0;
    std::map<uint64_t,unsigned> handles;bool haveRecords=false;
    if(managerOk(s,cargoManager,cargoVtable)){haveRecords=true;
        scan(s,cargoManager,[&](unsigned i,const uint8_t* b){if(inUse(b))handles.emplace(at<uint64_t>(b,0x18),i);});}
    size_t rows=0,withNodes=0,multi=0,disabled=0,found=0,missing=0,bad=0,mismatch=0;bool sorted=true,truncated=false;uint32_t lastUid=0;
    std::vector<std::string> us,st;
    std::vector<uint8_t> chunk(size_t(0x20)*64);
    for(int first=0;first<count;first+=64){
        const int n=std::min(64,count-first);const uint64_t from=slots+uint64_t(first)*0x20;
        const bool whole=s.readOnce(from,chunk.data(),size_t(n)*0x20);
        for(int k=0;k<n;++k){
            const int slot=first+k;uint8_t one[0x20];
            if(whole)std::memcpy(one,chunk.data()+size_t(k)*0x20,0x20);
            else if(!s.readOnce(from+uint64_t(k)*0x20,one,0x20)){++bad;
                if(rows<MaxRows){++rows;log("WCARGO row=gen slot="+std::to_string(slot)+" unreadable\n");}continue;}
            const uint64_t head=at<uint64_t>(one,0);const uint32_t seed=at<uint32_t>(one,8),uid=at<uint32_t>(one,0xc),time=at<uint32_t>(one,0x18);
            const uint16_t gen=at<uint16_t>(one,0x10),nodes=at<uint16_t>(one,0x12),flags=at<uint16_t>(one,0x16);
            if(slot&&uid<lastUid)sorted=false;
            lastUid=uid;
            {auto o=stream();o<<uid<<","<<seed;us.push_back(o.str());o<<","<<flags<<","<<nodes<<","<<time;st.push_back(o.str());}
            if(nodes)++withNodes;
            if(nodes>1)++multi;
            if(flags&0x80)++disabled;
            if(!(c.all||flags||nodes||time))continue;
            if(rows>=MaxRows){truncated=true;continue;}
            ++rows;
            std::optional<uint32_t> ruid,period;
            if(array){uint64_t res=0;uint32_t pair[2];
                if(s.read(array+uint64_t(gen)*8,&res,8)&&res&&res<UserLimit&&res<=UINT64_MAX-0x98&&s.read(res+0x90,pair,8)){ruid=pair[0];period=pair[1];}}
            auto o=stream();
            o<<"WCARGO row=gen slot="<<slot<<" gen="<<gen<<" uid="<<uid<<" ruid=";if(ruid)o<<*ruid;else o<<"?";
            o<<" period=";if(period)o<<*period;else o<<"?";
            o<<std::hex<<" seed=0x"<<seed<<" flags=0x"<<flags<<std::dec<<" nodes="<<nodes<<" time="<<time<<"\n";log(o.str());
            uint64_t node=head;unsigned walked=0;
            while(node&&node<UserLimit&&walked<MaxNodes){
                uint8_t nb[0x40];if(!s.read(node,nb,0x40))break;
                const uint64_t handle=at<uint64_t>(nb,0x20);++walked;
                auto p=stream();
                p<<"WCARGO row=node slot="<<slot<<" n="<<walked<<std::hex<<" handle=0x"<<handle<<" gentime="<<std::dec<<at<uint32_t>(nb,0x28)
                 <<std::hex<<" hash=0x"<<at<uint32_t>(nb,0x34)<<" cand=0x"<<at<uint32_t>(nb,0x3c)<<" crc=0x"<<at<uint32_t>(nb,0x38)<<" rec=";
                const auto it=handles.find(handle);
                if(!haveRecords)p<<"?";else if(it==handles.end()){p<<"none";++missing;}else{p<<std::dec<<it->second;++found;}
                p<<"\n";log(p.str());
                node=at<uint64_t>(nb,0);}
            if(walked!=nodes)++mismatch;
        }
    }
    auto o=stream();
    o<<"WCARGO row=end gen slots="<<count<<" rows="<<rows<<" sorted="<<(sorted?"yes":"no")<<" uid_seed_digest="<<hex64(fnv(us))<<" state_digest="<<hex64(fnv(st))
     <<" with_nodes="<<withNodes<<" multi_node="<<multi<<" node_mismatch="<<mismatch<<" disabled="<<disabled<<" rec_found="<<found<<" rec_missing="<<missing
     <<" unreadable="<<bad<<" truncated="<<(truncated?1:0)<<" resources="<<(array?"read":"unreadable")<<"\n";
    log(o.str());}

// ---- counter ----
void counter(const discovery::Sampler& s,const Log& log){
    uint64_t sys=0;
    if(!s.read(s.base+game::DSMissionSystem::Slot,&sys,8)||!sys||sys>=UserLimit){log("WCARGO row=counter unavailable: mission system unreadable\n");return;}
    uint32_t n=0,t=0;
    const bool rn=s.read(sys+game::DSMissionSystem::Records,&n,4),rt=s.read(sys+0xac,&t,4);
    auto o=stream();
    o<<"WCARGO row=counter system=0x"<<std::hex<<sys<<std::dec<<" counter=";if(rn)o<<n;else o<<"?";
    o<<" timebase=";if(rt)o<<t;else o<<"?";
    if(rn)o<<" next_id=0x"<<std::hex<<((uint64_t(10000000u+n)&0xffffff)|0x2000000000000000ull);
    o<<"\n";log(o.str());}

// ---- tag ----
std::string Tagger::refusal(const uint8_t* r,unsigned index,bool set) const{
    if(!inUse(r))return "the record is not in use";
    if(set){
#ifndef MUTANT_WORLDLAB_OVERWRITE
        if(!rp::guidNull(r+rp::GuidOffset))return "the record has a GUID already (a map item's): not overwritten";
#endif
        if(at<uint64_t>(r,0xb0))return "the record belongs to an order";
        if(r[0x20]!=7)return "not an ordinary item (kind "+std::to_string(unsigned(r[0x20]))+", not 7)";
        if(r[0x21]!=1)return "not lying in the world (location "+std::to_string(unsigned(r[0x21]))+")";
        return "";}
    const auto it=tagged_.find(index);
#ifndef MUTANT_WORLDLAB_UNTAGANY
    if(it==tagged_.end()||it->second!=at<uint64_t>(r,0x18))return "not tagged by this command (or the record was reused)";
#else
    (void)it;
#endif
    return "";}
void Tagger::tag(const discovery::Sampler& s,uint64_t manager,uint64_t vtable,const Command& c,const Writer& write,const Log& log){
    const bool set=c.verb==Command::Verb::Tag;const std::string name=set?"tag":"untag";
    const std::string head="WCARGO row="+name+" i="+std::to_string(c.index);
    if(!managerOk(s,manager,vtable)||c.index>=Max){log(head+" refused: cargo manager unreadable or different\n");return;}
    const uint64_t addr=manager+Records+uint64_t(Stride)*c.index;uint8_t r[Stride];
    if(!s.readOnce(addr,r,Stride)){log(head+" refused: the record is unreadable\n");return;}
    const std::string why=refusal(r,c.index,set);
    if(!why.empty()){log(head+" refused: "+why+"\n");return;}
    std::array<uint8_t,16> g{};if(set)g=c.guid;
    const bool wrote=write&&write(addr+rp::GuidOffset,g.data(),16);
    uint8_t after[Stride];const bool read=wrote&&s.readOnce(addr,after,Stride);
    const bool ok=read&&std::memcmp(after+rp::GuidOffset,g.data(),16)==0&&at<uint64_t>(after,0x18)==at<uint64_t>(r,0x18);
    auto o=stream();
    o<<head<<std::hex<<" handle=0x"<<at<uint64_t>(r,0x18)<<" was="<<rp::guidText(r+rp::GuidOffset)<<" now="<<(read?rp::guidText(after+rp::GuidOffset):std::string("?"))
     <<" result="<<(ok?"written":wrote?"readback differs":"write not possible")<<"\n";
    log(o.str());
    if(!ok)return;
    if(set)tagged_[c.index]=at<uint64_t>(r,0x18);else tagged_.erase(c.index);}
void muleFixRows(const std::vector<cargo::Record>& rs,const std::string& uuid,const char* when,const Log& log){
    unsigned n=0;
    for(auto& r:rs)if(r.mule==uuid&&(r.type==4||r.type==5)){
        ++n;auto o=stream();
        o<<"WCARGO row=mulefix when="<<when<<" uuid="<<uuid<<" i="<<r.index<<" handle=0x"<<std::hex<<r.slot<<std::dec<<" hash="<<r.hash
         <<" loc="<<unsigned(cargo::location(r))<<" carrier="<<unsigned(r.carrier)<<" amount="<<r.amount<<" cat="<<unsigned(r.type)<<"\n";
        log(o.str());}
    auto o=stream();o<<"WCARGO row=mulefix when="<<when<<" uuid="<<uuid<<" records="<<n<<"\n";log(o.str());
}

// ---- gather (C8) ----
std::string gatherRefusal(const uint8_t* r){
    if(!inUse(r))return "the record is not in use";
#ifndef MUTANT_WORLDLAB_GATHER_ANYLOC
    if(r[0x21]!=1)return "not lying in the world (location "+std::to_string(unsigned(r[0x21]))+", not 1)";
#endif
    return "";}
void gather(const discovery::Sampler& s,uint64_t manager,uint64_t vtable,const Command& c,const std::vector<mulecargo::Mule>& ms,const Take& take,const Log& log){
    const std::string head="WCARGO row=gather i="+std::to_string(c.index)+" uuid="+rp::guidText(c.guid.data());
    if(!managerOk(s,manager,vtable)||c.index>=Max){log(head+" refused: cargo manager unreadable or different\n");return;}
    const uint64_t addr=manager+Records+uint64_t(Stride)*c.index;uint8_t r[Stride];
    if(!s.readOnce(addr,r,Stride)){log(head+" refused: the record is unreadable\n");return;}
    const std::string why=gatherRefusal(r);
    if(!why.empty()){log(head+" refused: "+why+"\n");return;}
    const mulecargo::Mule* mule=nullptr;
    for(const auto& m:ms)if(m.actor.uuid==c.guid){mule=&m;break;}
    if(!mule){log(head+" refused: no live MULE has that locator UUID\n");return;}
    if(enemies::condition(mule->actor.state,mule->actor.flags)!=enemies::Up){log(head+" refused: the MULE is not standing\n");return;}
    const auto slotCarrier=[&](const uint8_t* b){uint64_t sl=at<uint64_t>(b,0x90),c=0;return sl&&sl<=UINT64_MAX-0x28&&s.readOnce(sl+0x28,&c,8)?c:0;};
    const auto state=[&](const uint8_t* b,const char* tag){
        auto o=stream();o<<" "<<tag<<": handle=0x"<<std::hex<<at<uint64_t>(b,0x18)<<std::dec<<" loc="<<unsigned(b[0x21])<<" carrier="<<unsigned(b[0x80])<<" cid=0x"<<std::hex<<at<uint32_t>(b,0x84)
         <<" slot90=0x"<<at<uint64_t>(b,0x90)<<" slot_carrier=0x"<<slotCarrier(b)<<" hash=0x"<<at<uint32_t>(b,0xc8)<<std::dec<<" cat="<<unsigned(b[0x104]);return o.str();};
    uint32_t flagsBefore=0,flagsAfter=0;const bool haveBefore=s.readOnce(mule->actor.address+game::DSMuleGameActor::LifeFlags,&flagsBefore,4);
    {auto o=stream();o<<head<<std::hex<<" actor=0x"<<mule->actor.address<<std::dec<<state(r,"before")<<std::hex<<" mule_flags=0x"<<(haveBefore?flagsBefore:0)<<"\n";log(o.str());}
    const auto taken=take?take(mule->actor.address,addr):std::nullopt;
    if(!taken){log(head+" refused: the game's take call is unavailable\n");return;}
    uint8_t after[Stride];const bool read=s.readOnce(addr,after,Stride);
    const bool haveAfter=s.readOnce(mule->actor.address+game::DSMuleGameActor::LifeFlags,&flagsAfter,4);
    const bool moved=read&&at<uint64_t>(after,0x18)==at<uint64_t>(r,0x18)&&after[0x21]==2&&after[0x80]==8;
    auto o=stream();o<<head<<(read?state(after,"after"):std::string(" after: unreadable"))<<std::hex<<" mule_flags=0x"<<(haveAfter?flagsAfter:0)<<" mule_carrier=0x"<<mule->carrierPtr<<std::dec
        <<" native="<<(*taken?"true":"false")<<" result="<<(moved?"on the MULE (location 2, carrier 8)":*taken?"native said true but the record is not on a MULE carrier":"not taken")<<"\n";
    log(o.str());}
// ---- take (C10) ----
std::optional<Port> porterBack(const discovery::Sampler& s,uint64_t entity){
    uint64_t comp=0,vt=0,carrier=0,slots=0;int32_t n=0;
    if(!entity||!s.readOnce(entity+game::DSPlayerEntity::CarrierComponent,&comp,8)||!comp||!s.readOnce(comp,&vt,8)||vt!=s.base+game::DSBaggage2CarrierComponent::Vtable
       ||!s.readOnce(comp+game::DSBaggage2CarrierComponent::Carrier,&carrier,8)||!carrier||!s.readOnce(carrier+game::DSBaggage2Carrier::SlotCount,&n,4)||n<=0||n>64||!s.readOnce(carrier+game::DSBaggage2Carrier::Slots,&slots,8)||!slots)return std::nullopt;
    for(int32_t i=0;i<n;++i){uint64_t slot=0;uint8_t type=0,category=0;
        if(!s.readOnce(slots+8ull*uint32_t(i),&slot,8)||!slot||!s.readOnce(slot,&category,1)||!s.readOnce(slot+1,&type,1))continue;
        if(type==BackPackSlot&&category==PlayerCarrier)return Port{carrier,slot};}
    return std::nullopt;}
std::string takeRefusal(const uint8_t* r){
    if(!inUse(r))return "the record is not in use";
#ifndef MUTANT_WORLDLAB_TAKE_ANYCARRIER
    if(r[0x21]!=2||r[0x80]!=MulePostCarrier)return "not on a MULE post carrier (location "+std::to_string(unsigned(r[0x21]))+", carrier "+std::to_string(unsigned(r[0x80]))+"; need 2 and 9)";
#endif
    return "";}
void take(const discovery::Sampler& s,uint64_t manager,uint64_t vtable,const Command& c,const std::optional<Port>& port,const Move& mv,const Log& log){
    const std::string head="WCARGO row=take i="+std::to_string(c.index);
    if(!managerOk(s,manager,vtable)||c.index>=Max){log(head+" refused: cargo manager unreadable or different\n");return;}
    const uint64_t addr=manager+Records+uint64_t(Stride)*c.index;uint8_t r[Stride];
    if(!s.readOnce(addr,r,Stride)){log(head+" refused: the record is unreadable\n");return;}
    const std::string why=takeRefusal(r);
    if(!why.empty()){log(head+" refused: "+why+"\n");return;}
    // The post's slot the record sits in: +90 -> slot, slot +0 the carrier type, +1 the slot type, +0x28 its carrier.
    const uint64_t holderSlot=at<uint64_t>(r,0x90);uint64_t holderCarrier=0;uint8_t holderType=0,holderCategory=0;
    if(!holderSlot||holderSlot>UINT64_MAX-0x28||!s.readOnce(holderSlot,&holderCategory,1)||!s.readOnce(holderSlot+1,&holderType,1)||!s.readOnce(holderSlot+0x28,&holderCarrier,8)||!holderCarrier){
        log(head+" refused: the post's slot is unreadable\n");return;}
    if(holderCategory!=MulePostCarrier){log(head+" refused: the record's slot is not a MULE post slot (carrier type "+std::to_string(unsigned(holderCategory))+")\n");return;}
    if(!port||!port->carrier||!port->slot){log(head+" refused: the porter's back slot was not found\n");return;}
    if(!mv.fits||!mv.remove||!mv.add){log(head+" refused: the game's calls are unavailable (not the game thread, or their bytes differ from the pinned image)\n");return;}
    const auto slotCarrier=[&](const uint8_t* b){uint64_t sl=at<uint64_t>(b,0x90),c=0;return sl&&sl<=UINT64_MAX-0x28&&s.readOnce(sl+0x28,&c,8)?c:0;};
    const auto state=[&](const uint8_t* b,const char* tag){
        auto o=stream();o<<" "<<tag<<": handle=0x"<<std::hex<<at<uint64_t>(b,0x18)<<std::dec<<" loc="<<unsigned(b[0x21])<<" carrier="<<unsigned(b[0x80])<<" cid=0x"<<std::hex<<at<uint32_t>(b,0x84)
         <<" slot90=0x"<<at<uint64_t>(b,0x90)<<" slot_carrier=0x"<<slotCarrier(b)<<" hash=0x"<<at<uint32_t>(b,0xc8)<<std::dec<<" cat="<<unsigned(b[0x104]);return o.str();};
    {auto o=stream();o<<head<<state(r,"before")<<std::hex<<" post_slot_type="<<std::dec<<unsigned(holderType)<<std::hex<<" porter_carrier=0x"<<port->carrier<<" porter_slot=0x"<<port->slot<<"\n";log(o.str());}
#ifndef MUTANT_WORLDLAB_TAKE_NOFIT
    if(!mv.fits(addr,port->slot)){log(head+" refused: the case does not fit the porter's back (the game's fit test); nothing was moved\n");return;}
#endif
    mv.remove(holderCarrier,addr,holderType);
    const bool added=mv.add(port->carrier,BackPackSlot,addr);
    uint8_t after[Stride];bool read=s.readOnce(addr,after,Stride);
    const auto onPorter=[&](const uint8_t* b){return at<uint64_t>(b,0x18)==at<uint64_t>(r,0x18)&&b[0x21]==2&&b[0x80]==PlayerCarrier&&at<uint64_t>(b,0x90)==port->slot;};
    const bool moved=read&&onPorter(after);
    std::string restored;
    if(!moved){
        // Never leave it in neither place: back onto the slot it came from (the same two calls), unless it is still there.
        const bool still=read&&after[0x21]==2&&after[0x80]==MulePostCarrier&&at<uint64_t>(after,0x90)==holderSlot;
        if(!still){const bool back=mv.add(holderCarrier,holderType,addr);read=s.readOnce(addr,after,Stride);
            restored=std::string(" restore_add=")+(back?"true":"false")+" restored="+(read&&after[0x21]==2&&after[0x80]==MulePostCarrier&&at<uint64_t>(after,0x90)==holderSlot?"yes":"no");}
        else restored=" restored=not needed";}
    auto o=stream();o<<head<<(read?state(after,"after"):std::string(" after: unreadable"))<<" native="<<(added?"true":"false")<<restored
        <<" result="<<(moved?"on the porter (location 2, carrier 1, back slot)":"not taken")<<"\n";
    log(o.str());}
// ---- postcheck (the baggage gate's post rule) ----
void postCheck(const discovery::Sampler& s,uint64_t manager,uint64_t vtable,const Command& c,const PostCheck& pc,const Log& log){
    const std::string head="WCARGO row=postcheck i="+std::to_string(c.index);
    if(!managerOk(s,manager,vtable)||c.index>=Max){log(head+" refused: cargo manager unreadable or different\n");return;}
    const uint64_t addr=manager+Records+uint64_t(Stride)*c.index;uint8_t r[Stride];
    if(!s.readOnce(addr,r,Stride)){log(head+" refused: the record is unreadable\n");return;}
    const std::string why=takeRefusal(r);   // the same: in use, location 2, carrier type 9
    if(!why.empty()){log(head+" refused: "+why+"\n");return;}
    const uint64_t slot=at<uint64_t>(r,0x90);uint8_t category=0,type=0;
    if(!slot||!s.readOnce(slot,&category,1)||!s.readOnce(slot+1,&type,1)){log(head+" refused: the post's slot is unreadable\n");return;}
#ifndef MUTANT_WORLDLAB_POSTCHECK_ANYSLOT
    if(category!=MulePostCarrier){log(head+" refused: the record's slot is not a MULE post slot (carrier type "+std::to_string(unsigned(category))+")\n");return;}
#endif
    if(!pc.check){log(head+" refused: the game's can-move check is unavailable (not the game thread, or its bytes differ from the pinned image)\n");return;}
    const uint64_t before=pc.refused?pc.refused():0;
    const auto answer=pc.check(slot);
    const uint64_t after=pc.refused?pc.refused():0;
    auto o=stream();o<<head<<std::hex<<" slot=0x"<<slot<<std::dec<<" slot_carrier="<<unsigned(category)<<" slot_type="<<unsigned(type)
        <<" gated="<<(pc.gated?"yes":"no")<<" posts_held="<<(pc.postsHeld?"yes":"no");
    if(!answer){o<<" result=unavailable\n";log(o.str());return;}
    o<<" answer="<<unsigned(answer->first)<<" reason="<<answer->second<<" gate_refused="<<before<<"->"<<after
     <<" result="<<(answer->first?"allowed (the game's own answer for an empty list)":after>before?"refused by the gate (the game's reason 3)":"refused (not by the gate)")<<"\n";
    log(o.str());}
}
