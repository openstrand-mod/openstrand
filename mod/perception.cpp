// perception.h: the lab lines, the reads and the filter's decision, without a game (perception_test.cpp).
#include "perception.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <sstream>
namespace mod::perception {
namespace {
template<class T> bool rd(const Read& r,uint64_t a,T& v){return a&&r(a,&v,sizeof v);}
uint64_t q(const Read& r,uint64_t a){uint64_t v=0;return rd(r,a,v)?v:0;}
int32_t i32(const Read& r,uint64_t a,int32_t fallback=-1){int32_t v=0;return rd(r,a,v)?v:fallback;}
bool heap(uint64_t p){return p>=0x10000&&p<0x800000000000ull&&!(p&7);}
std::optional<Vec3> place(const Read& r,uint64_t at){
    Vec3 v{};if(!at||!r(at,v.data(),sizeof v))return std::nullopt;
    for(double x:v)if(!std::isfinite(x)||std::fabs(x)>1e7)return std::nullopt;
    return v;}
double distance(const std::optional<Vec3>& a,const std::optional<Vec3>& b){
    return a&&b?std::sqrt(std::pow((*a)[0]-(*b)[0],2)+std::pow((*a)[1]-(*b)[1],2)+std::pow((*a)[2]-(*b)[2],2)):-1;}
// A JSON object built in order; values are numbers, booleans, hex strings or nested JSON.
class Obj {
    std::string s_="{";bool first_=true;
    Obj& key(const char* k){if(!first_)s_+=',';first_=false;s_+='"';s_+=k;s_+="\":";return *this;}
public:
    Obj& raw(const char* k,const std::string& v){key(k);s_+=v;return *this;}
    Obj& str(const char* k,const std::string& v){key(k);s_+='"';for(char c:v){if(c=='"'||c=='\\')s_+='\\';if(c>=0x20&&c<0x7f)s_+=c;}s_+='"';return *this;}
    Obj& hx(const char* k,uint64_t v){return str(k,hex(v));}
    Obj& num(const char* k,int64_t v){key(k);s_+=std::to_string(v);return *this;}
    Obj& dbl(const char* k,double v){key(k);char b[32];std::snprintf(b,sizeof b,"%.2f",std::isfinite(v)?v:-1.0);s_+=b;return *this;}
    Obj& yes(const char* k,bool v){key(k);s_+=v?"true":"false";return *this;}
    std::string done() const {return s_+"}";}
};
std::string list(const std::vector<std::string>& items){std::string s="[";for(size_t i=0;i<items.size();++i){if(i)s+=',';s+=items[i];}return s+"]";}
std::string quoted(const std::string& s){return "\""+s+"\"";}
std::string vec(const std::optional<Vec3>& v){if(!v)return "null";char b[96];std::snprintf(b,sizeof b,"[%.2f,%.2f,%.2f]",(*v)[0],(*v)[1],(*v)[2]);return b;}
std::optional<uint64_t> whole(const std::string& s,uint64_t hi){
    if(s.empty()||s.size()>9||s.find_first_not_of("0123456789")!=std::string::npos)return std::nullopt;
    const uint64_t v=std::stoull(s);if(v>hi)return std::nullopt;return v;}
std::optional<uint64_t> address(const std::string& s){
    if(s.size()<3||s.size()>14||s.compare(0,2,"0x")||s.find_first_not_of("0123456789abcdefABCDEF",2)!=std::string::npos)return std::nullopt;
    const uint64_t v=std::stoull(s.substr(2),nullptr,16);if(!v||v>=0x800000000000ull)return std::nullopt;return v;}
// A selector at w[i..]; `used` the words it took.
std::optional<Sel> selector(const std::vector<std::string>& w,size_t i,size_t& used){
    Sel s;used=0;if(i>=w.size())return std::nullopt;
    if(auto a=address(w[i])){s.kind=Sel::Address;s.address=*a;used=1;return s;}
    if(w[i]=="mule"&&i+1<w.size()){auto k=whole(w[i+1],63);if(!k)return std::nullopt;s.kind=Sel::Mule;s.index=uint32_t(*k);used=2;return s;}
    if(w[i]=="last"&&i+1<w.size()){auto m=whole(w[i+1],63);if(!m)return std::nullopt;s.kind=Sel::Last;s.member=uint32_t(*m);used=2;return s;}
    if(w[i]=="group"&&i+2<w.size()){auto g=whole(w[i+1],0xfffffff);auto m=whole(w[i+2],63);if(!g||!*g||!m)return std::nullopt;
        s.kind=Sel::Group;s.group=uint32_t(*g);s.member=uint32_t(*m);used=3;return s;}
    return std::nullopt;}
uint32_t stimId(const Read& r,uint64_t stim){uint32_t v=NoId;return rd(r,stim+StimId,v)?(v&IdMask):NoId;}
// The player channel (id 1) of N: its count and items; false when N's list does not hold one.
bool playerChannel(const Read& r,uint64_t n,int32_t& count,uint64_t& items){
    const int32_t cn=i32(r,n+NChannelCount);if(cn<=0||cn>32)return false;
    const uint64_t arr=q(r,n+NChannels);if(!arr)return false;
    for(int32_t i=0;i<cn;++i){const uint64_t c=q(r,arr+8*uint64_t(i));uint32_t id=0;
        if(!c||!rd(r,c+ChannelId,id)||id!=1)continue;
        count=i32(r,c+ChannelCount);items=q(r,c+ChannelItems);return count>=0&&count<=0x400&&items;}
    return false;}
void addSeen(std::array<std::atomic<uint32_t>,8>& seen,uint32_t id){
    const uint32_t v=id+1;
    for(auto& s:seen){uint32_t cur=s.load(std::memory_order_relaxed);if(cur==v)return;
        if(!cur&&s.compare_exchange_strong(cur,v,std::memory_order_relaxed))return;
        if(cur==v)return;}}
}

std::string hex(uint64_t v){char b[24];std::snprintf(b,sizeof b,"0x%llx",static_cast<unsigned long long>(v));return b;}
std::string where(uint64_t v,uint64_t base){
    if(base&&v>=base&&v<base+0x10000000){char b[32];std::snprintf(b,sizeof b,"image+0x%llx",static_cast<unsigned long long>(v-base));return b;}
    return hex(v);}
const char* verbName(Ask::Verb v){
    switch(v){case Ask::Mgr:return "mgr";case Ask::Ais:return "ais";case Ask::Ai:return "ai";case Ask::Stims:return "stims";case Ask::Body:return "body";
    case Ask::FilterOn:case Ask::FilterOff:case Ask::FilterStat:return "filter";case Ask::MuteOn:case Ask::MuteOff:case Ask::MuteStat:return "mute";
    case Ask::StimOn:case Ask::StimOff:case Ask::StimStat:return "stim";}
    return "?";}
const char* modeName(Mode m){switch(m){case Mode::Off:return "off";case Mode::Count:return "count";case Mode::Block1:return "block1";case Mode::Swap:return "swap";case Mode::Noop:return "noop";}return "?";}
bool residentOnly(const Ask& a){
    if(a.verb==Ask::Body||a.verb>=Ask::FilterOn)return true;
    return (a.verb==Ask::Ai)&&(a.sel.kind==Sel::Group||a.sel.kind==Sel::Last);}
std::string refusal(const Gate& g,const Ask& a){
#ifndef MUTANT_PERCEPTION_RELEASE
    if(g.release)return "a release build has no lab instruments";
#endif
    if(!g.lab)return "needs puppet_probe (the lab's command files)";
    const bool writes=a.verb==Ask::FilterOn||a.verb==Ask::FilterOff||a.verb==Ask::MuteOn||a.verb==Ask::MuteOff||a.verb==Ask::StimOn||a.verb==Ask::StimOff;
    if(writes&&!g.thread)return "not on the game thread";
    return "";}

std::optional<Ask> parse(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;for(std::string x;in>>x;)w.push_back(x);
    if(stamp.empty()||w.size()<3||w[0]!="perc"||w.back()!=stamp)return std::nullopt;
    w.pop_back();const std::string v=w[1];const size_t n=w.size();Ask a;size_t used=0;
    if(v=="mgr"&&n==2){a.verb=Ask::Mgr;return a;}
    if(v=="ais"&&(n==2||n==3)){a.verb=Ask::Ais;a.n=24;if(n==3){auto k=whole(w[2],64);if(!k||!*k)return std::nullopt;a.n=uint32_t(*k);}return a;}
    if(v=="stims"&&(n==2||n==3)){a.verb=Ask::Stims;a.n=32;if(n==3){auto k=whole(w[2],128);if(!k||!*k)return std::nullopt;a.n=uint32_t(*k);}return a;}
    if(v=="body"&&n==3){auto k=whole(w[2],64);if(!k)return std::nullopt;a.verb=Ask::Body;a.n=uint32_t(*k);return a;}
    if(v=="ai"){auto s=selector(w,2,used);if(!s||2+used!=n)return std::nullopt;a.verb=Ask::Ai;a.sel=*s;return a;}
    if(v=="filter"||v=="mute"){
        const bool filter=v=="filter";
        if(n==2){a.verb=filter?Ask::FilterStat:Ask::MuteStat;return a;}
        if(n==3&&w[2]=="off"){a.verb=filter?Ask::FilterOff:Ask::MuteOff;return a;}
        auto s=selector(w,2,used);if(!s)return std::nullopt;size_t i=2+used;if(i>=n)return std::nullopt;
        a.verb=filter?Ask::FilterOn:Ask::MuteOn;a.sel=*s;const std::string m=w[i];
        if(m=="count"&&i+1==n){a.mode=Mode::Count;return a;}
        if(filter&&m=="block1"&&i+1==n){a.mode=Mode::Block1;return a;}
        if(filter&&m=="swap"&&i+2==n){auto id=whole(w[i+1],IdMask-1);if(!id)return std::nullopt;a.mode=Mode::Swap;a.id=uint32_t(*id);return a;}
        if(!filter&&m=="noop"&&i+1==n){a.mode=Mode::Noop;return a;}
        return std::nullopt;}
    if(v=="stim"){
        if(n==2){a.verb=Ask::StimStat;return a;}
        if(n==3&&w[2]=="off"){a.verb=Ask::StimOff;return a;}
        auto b=whole(w[2],64);if(!b||!*b)return std::nullopt;   // body 0 is the porter: he has his own
        a.verb=Ask::StimOn;a.n=uint32_t(*b);
        for(size_t i=3;i<n;i+=2){if(i+1>=n)return std::nullopt;
            if(w[i]=="id"){auto id=whole(w[i+1],IdMask-1);if(!id)return std::nullopt;a.id=uint32_t(*id);}
            else if(w[i]=="secs"){auto s=whole(w[i+1],StimMaxSecs);if(!s||!*s)return std::nullopt;a.secs=uint32_t(*s);}
            else return std::nullopt;}
        return a;}
    return std::nullopt;}

uint64_t aiEntity(const Read& r,uint64_t ai){
    const uint64_t owner=q(r,ai+AiOwner);if(!owner)return 0;
    if(q(r,owner+ComponentAi)!=ai&&q(r,owner+ComponentAiAgain)!=ai)return 0;
    return q(r,owner+ComponentOwner);}
std::vector<AiSeen> aiList(const Read& r,const World& w){
    std::vector<AiSeen> out;const uint64_t mgr=q(r,w.base+AiManagerSlot);if(!mgr)return out;
    const int32_t n=i32(r,mgr+MgrAiCount);const uint64_t items=q(r,mgr+MgrAiItems);
    if(n<=0||uint32_t(n)>MaxAis||!items)return out;
    std::vector<uint64_t> ais(static_cast<size_t>(n));if(!r(items,ais.data(),8*ais.size()))return out;
    for(uint64_t ai:ais){if(!ai)continue;AiSeen s;s.ai=ai;s.vtable=q(r,ai);s.stateKnown=rd(r,ai+AiState,s.state);
        s.n=q(r,ai+AiNotice);s.filter=s.n?q(r,s.n+NFilter):0;s.entity=aiEntity(r,ai);
        if(s.entity)s.at=place(r,s.entity+EntityPosition);
        s.distance=distance(s.at,w.porterAt);out.push_back(s);}
    std::stable_sort(out.begin(),out.end(),[](const AiSeen& a,const AiSeen& b){
        if((a.distance>=0)!=(b.distance>=0))return a.distance>=0;
        return a.distance>=0&&a.distance<b.distance;});
    return out;}
uint64_t pick(const std::vector<AiSeen>& ais,const Sel& s,uint64_t base){
    if(s.kind==Sel::Address){for(const auto& a:ais)if(a.ai==s.address)return a.ai;return 0;}
    if(s.kind!=Sel::Mule)return 0;
    uint32_t k=0;
    for(const auto& a:ais){
#ifndef MUTANT_PERCEPTION_PICK_ANY
        if(!a.mule(base))continue;
#endif
        if(k++==s.index)return a.ai;}
    return 0;}

std::string mgrJson(const Read& r,const World& w){
    Obj o;const uint64_t mgr=q(r,w.base+AiManagerSlot),game=q(r,w.base+AiManagerGameSlot);
    o.hx("mgr",mgr).hx("mgr_game",game).yes("same",mgr&&mgr==game).hx("ctx",mgr?mgr+MgrContext:0);
    const int32_t n=mgr?i32(r,mgr+MgrAiCount):-1;const uint64_t items=mgr?q(r,mgr+MgrAiItems):0;
    int64_t read=0,equal=0,zero=0;std::vector<std::string> others;std::set<uint64_t> otherSet;uint64_t firstCtx=0;
    if(n>0&&uint32_t(n)<=MaxAis&&items){std::vector<uint64_t> ais(static_cast<size_t>(n));
        if(r(items,ais.data(),8*ais.size()))for(uint64_t ai:ais){uint64_t c=0;if(!ai||!rd(r,ai+AiContext,c))continue;++read;
            if(!firstCtx)firstCtx=c;
            if(c==mgr+MgrContext)++equal;else if(!c)++zero;else if(otherSet.insert(c).second&&others.size()<4)others.push_back(quoted(hex(c)));}}
    o.num("ais",n).num("ai_ctx_read",read).num("ai_ctx_equal",equal).num("ai_ctx_zero",zero).raw("ai_ctx_other",list(others));
    const uint64_t pm=q(r,w.base+PlayerManagerSlot);o.hx("pm",pm);
    auto players=[&](uint64_t countAt,uint64_t itemsAt,std::vector<uint64_t>& got){
        std::vector<std::string> rows;const int32_t c=pm?i32(r,pm+countAt):-1;const uint64_t it=pm?q(r,pm+itemsAt):0;
        if(c>0&&c<=16&&it)for(int32_t i=0;i<c;++i){const uint64_t p=q(r,it+8*uint64_t(i));got.push_back(p);uint32_t idx=0xffffffff;rd(r,p+PlayerIndex,idx);
            rows.push_back(Obj().hx("p",p).num("index",idx==0xffffffff?-1:int64_t(idx)).hx("entity",q(r,p+PlayerEntity)).done());}
        return Obj().num("count",c).raw("players",list(rows)).done();};
    std::vector<uint64_t> list0,list3;o.raw("list0",players(PmList0Count,PmList0Items,list0)).raw("list3",players(PmList3Count,PmList3Items,list3));
    // The records, from the manager's own base (the AI's context +0x70 is the first record's Player*).
    std::vector<std::string> recs;bool follows=mgr!=0;
    for(unsigned i=0;i<Records&&mgr;++i){const uint64_t R=mgr+MgrRecords+i*RecordStride;const uint64_t p=q(r,R+RecPlayer);
        uint8_t seen=0,heard=0,ident=0;rd(r,R+RecSeen,seen);rd(r,R+RecHeard,heard);rd(r,R+RecIdentified,ident);
        int64_t in0=-1;for(size_t k=0;k<list0.size();++k)if(p&&list0[k]==p)in0=int64_t(k);
        const uint64_t want=i<list0.size()?list0[i]:0;
#ifndef MUTANT_PERCEPTION_FOLLOW_ANY
        if(p!=want)follows=false;
#endif
        recs.push_back(Obj().num("i",i).hx("player",p).hx("object",q(r,R+RecObject)).num("in_list0",in0).num("seen",seen).num("heard",heard)
            .num("identified",ident).num("knowers",i32(r,R+RecKnowersCount,0)).done());}
    o.raw("records",list(recs)).yes("records_follow_list0",follows&&!list0.empty());
    o.yes("first_ctx_plus70_is_record0",firstCtx&&q(r,firstCtx+0x70)==(mgr?q(r,mgr+MgrRecords):1));
    return o.done();}

std::string aisJson(const Read& r,const World& w,unsigned n){
    const auto ais=aiList(r,w);std::vector<std::string> rows;unsigned mules=0;
    for(const auto& a:ais)if(a.mule(w.base))++mules;
    for(size_t i=0;i<ais.size()&&i<n;++i){const auto& a=ais[i];
        rows.push_back(Obj().hx("ai",a.ai).str("vt",where(a.vtable,w.base)).num("state",a.stateKnown?a.state:-1).hx("n",a.n).str("filter",where(a.filter,w.base))
            .yes("mule",a.mule(w.base)).hx("entity",a.entity).raw("at",vec(a.at)).dbl("distance",a.distance).hx("target",q(r,a.ai+AiTarget))
            .num("threats",i32(r,a.ai+AiThreatCount)).num("alert",i32(r,a.ai+AiAlert)).done());}
    return Obj().num("count",int64_t(ais.size())).num("mules",mules).raw("porter_at",vec(w.porterAt)).raw("ais",list(rows)).done();}

std::string aiJson(const Read& r,const World& w,uint64_t ai){
    Obj o;const uint64_t mgr=q(r,w.base+AiManagerSlot);
    const uint64_t pObj=w.porter?q(r,w.porter+EntityObject):0,bObj=w.body?q(r,w.body+EntityObject):0;
    o.hx("ai",ai).str("vt",where(q(r,ai),w.base)).hx("porter",w.porter).hx("porter_object",pObj).hx("body",w.body).hx("body_object",bObj);
    uint8_t st=0xff,dirty=0xff;rd(r,ai+AiState,st);rd(r,ai+AiDirty,dirty);o.num("state",st).num("dirty",dirty);
    const uint64_t ctx=q(r,ai+AiContext);o.hx("ctx",ctx).yes("ctx_is_mgr",mgr&&ctx==mgr+MgrContext);
    const uint64_t entity=aiEntity(r,ai);o.hx("entity",entity).raw("at",vec(entity?place(r,entity+EntityPosition):std::nullopt));
    // H2: the dependency set.
    {const int32_t c=i32(r,ai+AiDepsCount);const uint64_t it=q(r,ai+AiDeps);std::vector<std::string> items;int64_t porterAt=-1,bodyAt=-1;
     if(c>0&&c<=1024&&it){const size_t k=std::min<size_t>(size_t(c),64);std::vector<uint64_t> v(k);
        if(r(it,v.data(),8*k))for(size_t i=0;i<k;++i){if(items.size()<16)items.push_back(quoted(hex(v[i])));
            if(w.porter&&(v[i]==w.porter||v[i]==w.porter+0x20)&&porterAt<0)porterAt=int64_t(i);
            if(w.body&&(v[i]==w.body||v[i]==w.body+0x20)&&bodyAt<0)bodyAt=int64_t(i);}}
     o.raw("deps",Obj().num("count",c).hx("items_at",it).raw("items",list(items)).num("porter",porterAt).num("body",bodyAt).done());}
    // Threat records: the live list, and all 32 slots' objects (the free ones are H4's write watches).
    {const int32_t c=i32(r,ai+AiThreatCount);std::vector<std::string> recs,freeSlots;bool porter=false,body=false;
     if(c>0&&c<=int32_t(ThreatSlots))for(int32_t i=0;i<c;++i){const uint64_t rec=q(r,ai+AiThreatList+8*uint64_t(i));if(!rec)continue;
        const uint64_t obj=q(r,rec+ThreatObject);uint32_t ts=0;rd(r,rec+ThreatState,ts);
        const int64_t slot=rec>=ai+AiThreats&&rec<ai+AiThreats+ThreatSlots*ThreatStride&&!((rec-ai-AiThreats)%ThreatStride)?int64_t((rec-ai-AiThreats)/ThreatStride):-1;
        porter=porter||(pObj&&obj==pObj);body=body||(bObj&&obj==bObj);
        recs.push_back(Obj().num("slot",slot).hx("record",rec).hx("object",obj).num("state",ts).yes("porter",pObj&&obj==pObj).yes("body",bObj&&obj==bObj).done());}
     for(unsigned i=0;i<ThreatSlots;++i){uint64_t obj=1;if(rd(r,ai+AiThreats+i*ThreatStride+ThreatObject,obj)&&!obj)freeSlots.push_back(std::to_string(i));}
     o.raw("threats",Obj().num("count",c).hx("slots_at",ai+AiThreats).num("stride",ThreatStride).raw("records",list(recs)).raw("free",list(freeSlots))
        .yes("porter",porter).yes("body",body).done());}
    const uint64_t target=q(r,ai+AiTarget);
    o.num("alert",i32(r,ai+AiAlert)).num("wanted",i32(r,ai+AiAlert+4)).hx("target",target).yes("target_porter",pObj&&(target==pObj||q(r,target)==pObj))
        .yes("target_body",bObj&&(target==bObj||q(r,target)==bObj));
    // N: the notice filter, the channels, the knowledge.
    const uint64_t n=q(r,ai+AiNotice);o.hx("n",n).yes("n_ai_ok",n&&q(r,n+NAi)==ai);
    if(n){o.str("filter",where(q(r,n+NFilter),w.base)).str("filter2",where(q(r,n+NFilter2),w.base)).yes("mule_filter",q(r,n+NFilter)==w.base+MuleFilter);
        std::vector<std::string> chans;const int32_t cn=i32(r,n+NChannelCount);const uint64_t arr=q(r,n+NChannels);
        if(cn>0&&cn<=32&&arr)for(int32_t i=0;i<cn;++i){const uint64_t c=q(r,arr+8*uint64_t(i));if(!c)continue;uint32_t id=0;rd(r,c+ChannelId,id);
            const int32_t cc=i32(r,c+ChannelCount);const uint64_t it=q(r,c+ChannelItems);std::vector<std::string> es;
            if(cc>0&&cc<=0x400&&it)for(int32_t k=0;k<cc&&k<int32_t(ShownEntries);++k){const uint64_t stim=q(r,it+uint64_t(k)*EntrySize);const uint64_t src=stim?q(r,stim+StimSource):0;
                es.push_back(Obj().hx("stim",stim).hx("source",src).hx("id",stimId(r,stim)).yes("porter",pObj&&src==pObj).yes("body",bObj&&src==bObj)
                    .raw("at",vec(stim?place(r,stim+StimPosition):std::nullopt)).done());}
            chans.push_back(Obj().hx("channel",c).num("id",id).num("count",cc).hx("items",it).raw("entries",list(es)).done());}
        o.raw("channels",list(chans));
        // Knowledge (N+0x568): groups {i32 count, items} at +0x30, their count at +0x28 [guess]; items 0x80 bytes.
        std::vector<std::string> groups;const int32_t gn=i32(r,n+NStore+StoreGroupCount);const uint64_t ga=q(r,n+NStore+StoreGroups);
        if(gn>0&&gn<=64&&ga)for(int32_t g=0;g<gn;++g){const uint64_t at=ga+0x10*uint64_t(g);const int32_t ic=i32(r,at);const uint64_t it=q(r,at+8);
            if(ic<=0||ic>256||!it)continue;
            uint32_t kind=0;rd(r,it+KnowledgeKind,kind);std::vector<std::string> ids;bool same=true;
            for(int32_t k=0;k<ic&&k<8;++k){uint32_t kk=0,id=NoId;rd(r,it+uint64_t(k)*KnowledgeSize+KnowledgeKind,kk);rd(r,it+uint64_t(k)*KnowledgeSize+KnowledgeId,id);
                same=same&&kk==kind;ids.push_back(quoted(hex(id&IdMask)));}
            groups.push_back(Obj().num("kind",kind).num("count",ic).yes("kinds_agree",same).raw("ids",list(ids)).done());}
        o.raw("knowledge",list(groups)).str("knowledge_layout","guess");}
    return o.done();}

std::string stimsJson(const Read& r,const World& w,unsigned n){
    const uint64_t mgr=q(r,w.base+AiManagerSlot);const uint64_t pObj=w.porter?q(r,w.porter+EntityObject):0,bObj=w.body?q(r,w.body+EntityObject):0;
    struct Node {uint64_t at=0,vt=0,src=0;uint32_t id=NoId;float duration=0;std::optional<Vec3> pos;double d=-1;};std::vector<Node> nodes;
    uint64_t p=mgr?q(r,mgr+MgrStimHead):0;unsigned porter=0,body=0;
    for(unsigned i=0;p&&i<MaxStims;++i){Node x;x.at=p;x.vt=q(r,p);x.src=q(r,p+StimSource);x.id=stimId(r,p);rd(r,p+StimDuration,x.duration);
        x.pos=place(r,p+StimPosition);x.d=distance(x.pos,w.porterAt);if(pObj&&x.src==pObj)++porter;if(bObj&&x.src==bObj)++body;nodes.push_back(x);p=q(r,p+StimNext);}
    const size_t total=nodes.size();
    std::stable_sort(nodes.begin(),nodes.end(),[](const Node& a,const Node& b){if((a.d>=0)!=(b.d>=0))return a.d>=0;return a.d>=0&&a.d<b.d;});
    std::vector<std::string> rows;
    for(size_t i=0;i<nodes.size()&&i<n;++i){const auto& x=nodes[i];
        rows.push_back(Obj().hx("node",x.at).str("vt",where(x.vt,w.base)).hx("source",x.src).hx("id",x.id).dbl("duration",x.duration).yes("porter",pObj&&x.src==pObj)
            .yes("body",bObj&&x.src==bObj).raw("at",vec(x.pos)).dbl("distance",x.d).done());}
    return Obj().num("count",int64_t(total)).num("porter_nodes",porter).num("body_nodes",body).hx("porter_object",pObj).hx("body_object",bObj).raw("nodes",list(rows)).done();}

uint64_t visualComponent(const Read& r,uint64_t base,uint64_t e){
    const int32_t c=i32(r,e+EntityComponentCount);const uint64_t arr=q(r,e+EntityComponents);if(c<=0||c>256||!arr)return 0;
    for(int32_t i=0;i<c;++i){const uint64_t comp=q(r,arr+8*uint64_t(i));if(comp&&q(r,comp)==base+VisualComponentVtable)return comp;}
    return 0;}
std::string bodyJson(const Read& r,const World& w,uint64_t e,unsigned index){
    Obj o;o.num("body",index).hx("entity",e);if(!e)return o.done();
    uint32_t id=NoId;rd(r,e+EntityActorId,id);
    o.hx("object",q(r,e+EntityObject)).hx("actor_id",id).hx("flags",q(r,e+EntityFlags)).raw("at",vec(place(r,e+EntityPosition))).num("components",i32(r,e+EntityComponentCount));
    const uint64_t comp=visualComponent(r,w.base,e);o.hx("visual_component",comp);
    if(comp){const uint64_t res=q(r,comp+ComponentResource),sres=res?q(r,res+ComponentResStim):0;float dur=0;rd(r,sres+ResourceDuration,dur);
        o.hx("component_stim",q(r,comp+VisualComponentStim)).hx("stim_resource",sres).str("stim_resource_vt",where(q(r,sres),w.base)).dbl("duration",dur);}
    return o.done();}

uint64_t findNoPerception(const Read& r,uint64_t base,uint64_t ai,uint64_t actor,uint64_t* holder){
    const uint64_t vt=base+NoPercVtable;constexpr size_t Bytes=0x6000,Chunk=0x200;std::vector<uint64_t> v(Bytes/8);
    for(size_t off=0;off<Bytes;off+=Chunk)if(!r(ai+off,reinterpret_cast<uint8_t*>(v.data())+off,Chunk))std::memset(reinterpret_cast<uint8_t*>(v.data())+off,0,Chunk);
    auto ok=[&](uint64_t comp){if(!actor)return true;const uint64_t x=q(r,comp+NoPercHolder);return x&&q(r,x+NoPercActor)==actor;};
    for(size_t i=0;i<v.size();++i)if(v[i]==vt&&ok(ai+8*i)){if(holder)*holder=ai+8*i;return ai+8*i;}   // embedded in the AI
    std::set<uint64_t> done;
    for(size_t i=0;i<v.size();++i){const uint64_t p=v[i];if(!heap(p)||!done.insert(p).second)continue;
        if(q(r,p)==vt&&ok(p)){if(holder)*holder=ai+8*i;return p;}}
    return 0;}

// ---- the filter ----
void FilterSlot::reset(){
    for(auto& c:calls)c=0;
    rejected=0;swapped=0;swapMissing=0;chanFound=0;chanMissing=0;maxCount=0;
    for(auto& h:countHist)h=0;
    for(auto& x:lastIds)x=NoId;
    for(auto& s:idsSeen)s=0;}
Verdict decide(FilterSlot& s,uint8_t kind,uint64_t entry,uint64_t n,const Read& r,const Write& w){
    s.calls[std::min<unsigned>(kind,MaxKinds-1)].fetch_add(1,std::memory_order_relaxed);
    if(kind!=1)return Verdict::Original;
    const Mode mode=Mode(s.mode.load(std::memory_order_relaxed));
    int32_t count=0;uint64_t items=0;
    if(playerChannel(r,n,count,items)&&items==entry){s.chanFound.fetch_add(1,std::memory_order_relaxed);
        s.countHist[std::min<int32_t>(std::max(count,1),4)-1].fetch_add(1,std::memory_order_relaxed);
        uint32_t m=s.maxCount.load(std::memory_order_relaxed);while(uint32_t(count)>m&&!s.maxCount.compare_exchange_weak(m,uint32_t(count),std::memory_order_relaxed)){}
        const int32_t shown=std::min<int32_t>(count,64);int32_t at=-1;const uint32_t want=s.want.load(std::memory_order_relaxed);
        for(int32_t k=0;k<shown;++k){const uint32_t id=stimId(r,q(r,items+uint64_t(k)*EntrySize));if(k<int32_t(ShownIds))s.lastIds[size_t(k)].store(id,std::memory_order_relaxed);
            if(id!=NoId)addSeen(s.idsSeen,id);
            if(at<0&&id==want)at=k;}
        for(int32_t k=shown;k<int32_t(ShownIds);++k)s.lastIds[size_t(k)].store(NoId,std::memory_order_relaxed);
        if(mode==Mode::Swap){
#ifdef MUTANT_PERCEPTION_SWAP_NONE
            at=0;
#endif
            if(at>0){std::array<uint8_t,EntrySize> a{},b{};const uint64_t pa=items,pb=items+uint64_t(at)*EntrySize;
                if(r(pa,a.data(),a.size())&&r(pb,b.data(),b.size())&&w(pa,b.data(),b.size())&&w(pb,a.data(),a.size()))s.swapped.fetch_add(1,std::memory_order_relaxed);}
            else if(at<0)s.swapMissing.fetch_add(1,std::memory_order_relaxed);}}
    else s.chanMissing.fetch_add(1,std::memory_order_relaxed);
#ifndef MUTANT_PERCEPTION_BLOCK_NONE
    if(mode==Mode::Block1){s.rejected.fetch_add(1,std::memory_order_relaxed);return Verdict::Reject;}
#endif
    return Verdict::Original;}
std::string filterJson(const std::array<FilterSlot,FilterSlots>& slots,uint64_t base){
    std::vector<std::string> rows;
    for(size_t i=0;i<slots.size();++i){const auto& s=slots[i];if(!s.n.load())continue;
        std::vector<std::string> calls,hist,last,seen;
        for(unsigned k=0;k<MaxKinds;++k)if(const uint64_t c=s.calls[k].load())calls.push_back("\""+std::to_string(k)+"\":"+std::to_string(c));
        for(const auto& h:s.countHist)hist.push_back(std::to_string(h.load()));
        for(const auto& x:s.lastIds)last.push_back(quoted(hex(x.load())));
        for(const auto& x:s.idsSeen)if(const uint32_t v=x.load())seen.push_back(quoted(hex(v-1)));
        std::string c="{";for(size_t k=0;k<calls.size();++k){if(k)c+=',';c+=calls[k];}c+="}";
        rows.push_back(Obj().num("slot",int64_t(i)).hx("n",s.n).hx("ai",s.ai).str("original",where(s.original,base)).str("mode",modeName(Mode(s.mode.load())))
            .num("want",s.want).yes("live",s.live).raw("calls",c).num("rejected",int64_t(s.rejected)).num("swapped",int64_t(s.swapped)).num("swap_missing",int64_t(s.swapMissing))
            .num("channel_found",int64_t(s.chanFound)).num("channel_missing",int64_t(s.chanMissing)).raw("count_hist",list(hist)).num("max_count",s.maxCount)
            .raw("last_ids",list(last)).raw("ids_seen",list(seen)).done());}
    return Obj().raw("slots",list(rows)).done();}
FilterSlot* filterFind(Filters& f,uint64_t n){
    if(!n)return nullptr;
    for(auto& s:f)if(s.n.load(std::memory_order_acquire)==n)return &s;
    return nullptr;}
std::string filterInstall(Filters& f,uint64_t ai,Mode m,uint32_t want,uint64_t ours,const Read& r,const Write& w){
    if(m!=Mode::Count&&m!=Mode::Block1&&m!=Mode::Swap)return "no such filter mode";
    const uint64_t n=q(r,ai+AiNotice);if(!n)return "the AI has no notice object (AI+0x3ad8)";
    if(q(r,n+NAi)!=ai)return "N+0x28 is not this AI";
    uint64_t cur=0;if(!rd(r,n+NFilter,cur))return "N+0x560 is unreadable";
    FilterSlot* s=filterFind(f,n);
    if(cur==ours){if(!s||!s->live)return "N+0x560 is the mod's filter but no live slot holds it";
        s->want.store(want,std::memory_order_relaxed);s->mode.store(uint8_t(m),std::memory_order_release);return "";}
    if(!s)for(auto& x:f)if(!x.n.load()){s=&x;break;}
    if(!s)for(auto& x:f)if(!x.live.load()){s=&x;break;}
    if(!s)return "every filter slot is live (perc filter off)";
    s->live=false;s->reset();s->ai=ai;s->original.store(cur,std::memory_order_release);s->want=want;s->mode.store(uint8_t(m),std::memory_order_release);
    s->n.store(n,std::memory_order_release);s->live=true;
    if(!w(n+NFilter,&ours,8)){s->live=false;return "the write of N+0x560 was refused";}
    return "";}
unsigned filterRestore(Filters& f,uint64_t ours,const Read& r,const Write& w,unsigned* skipped){
    unsigned done=0,skip=0;
    for(auto& s:f){if(!s.live)continue;const uint64_t n=s.n.load();uint64_t cur=0;
#ifndef MUTANT_PERCEPTION_RESTORE_ANY
        if(!rd(r,n+NFilter,cur)||cur!=ours||q(r,n+NAi)!=s.ai.load()){s.live=false;++skip;continue;}
#endif
        const uint64_t o=s.original.load();if(w(n+NFilter,&o,8))++done;else ++skip;s.live=false;}
    if(skipped)*skipped=skip;
    return done;}

// ---- the mute ----
std::array<uint8_t,ThunkSize> thunk(Mode m,uint64_t target){
    std::array<uint8_t,ThunkSize> b{};b.fill(0xcc);
    const uint8_t inc[8]{0xf0,0x48,0xff,0x05,uint8_t(ThunkCounter-8),0,0,0};   // lock inc qword [rip+8] -> +16
    std::memcpy(b.data(),inc,8);
    if(m==Mode::Noop)b[8]=0xc3;
    else{const uint8_t jmp[6]{0xff,0x25,uint8_t(ThunkTarget-14),0,0,0};std::memcpy(b.data()+8,jmp,6);}   // jmp [rip+10] -> +24
    std::memset(b.data()+ThunkCounter,0,8);
#ifndef MUTANT_PERCEPTION_THUNK_TARGET
    std::memcpy(b.data()+ThunkTarget,&target,8);
#endif
    return b;}
std::array<uint64_t,NoPercSlots+1> vtableCopy(const std::array<uint64_t,NoPercSlots+1>& original,uint64_t fn){
    auto c=original;c[1+NoPercSlot]=fn;return c;}
std::string muteJson(const std::array<MuteSlot,MuteSlots>& slots,const Read& r,uint64_t base){
    std::vector<std::string> rows;
    for(size_t i=0;i<slots.size();++i){const auto& s=slots[i];if(!s.component)continue;uint64_t calls=0;if(s.code)rd(r,uint64_t(s.code)+ThunkCounter,calls);
        rows.push_back(Obj().num("slot",int64_t(i)).hx("component",s.component).hx("ai",s.ai).str("mode",modeName(s.mode)).yes("live",s.live)
            .num("calls",int64_t(calls)).yes("copy_in_place",s.copy&&q(r,s.component)==uint64_t(s.copy)+8).str("vtable_now",where(q(r,s.component),base)).done());}
    return Obj().raw("slots",list(rows)).done();}
std::string muteInstall(Mutes& m,uint64_t base,uint64_t ai,uint64_t actor,Mode mode,const Read& r,const Write& w,const Alloc& alloc,uint64_t* component){
    if(mode!=Mode::Count&&mode!=Mode::Noop)return "no such mute mode";
    const uint64_t comp=findNoPerception(r,base,ai,actor);if(component)*component=comp;
    if(!comp)return "no DSMuleNoPerceptionKnowledgeComponent one pointer from the AI";
    for(const auto& s:m)if(s.live&&s.component==comp)return "already muted (perc mute off first)";
    const uint64_t vt=q(r,comp);if(vt!=base+NoPercVtable)return "its vtable is not DSMuleNoPerceptionKnowledgeComponent's";
    std::array<uint64_t,NoPercSlots+1> orig{};if(!r(vt-8,orig.data(),sizeof orig))return "its vtable is unreadable";
    if(orig[1+NoPercSlot]!=base+NoPercUpdate)return "its slot 5 is not the update 0x2ae7c30";
    std::array<uint8_t,NoPercBytes.size()> pin{};if(!r(base+NoPercUpdate,pin.data(),pin.size())||pin!=NoPercBytes)return "the update's first bytes differ";
    MuteSlot* s=nullptr;for(auto& x:m)if(!x.live&&!x.component){s=&x;break;}
    if(!s)for(auto& x:m)if(!x.live){s=&x;break;}
    if(!s)return "every mute slot is live (perc mute off)";
    uint8_t* code=alloc(ThunkSize,true);uint8_t* copy=alloc(8*(NoPercSlots+1),false);if(!code||!copy)return "no memory";
    const auto t=thunk(mode,base+NoPercUpdate);std::memcpy(code,t.data(),t.size());
    const auto c=vtableCopy(orig,uint64_t(code));std::memcpy(copy,c.data(),sizeof c);
    *s=MuteSlot{comp,ai,vt,copy,code,mode,false};
    const uint64_t nv=uint64_t(copy)+8;if(!w(comp,&nv,8))return "the write of the component's vtable was refused";
    s->live=true;return "";}
unsigned muteRestore(Mutes& m,const Read& r,const Write& w,unsigned* skipped){
    unsigned done=0,skip=0;
    for(auto& s:m){if(!s.live)continue;s.live=false;
#ifndef MUTANT_PERCEPTION_RESTORE_ANY
        if(q(r,s.component)!=uint64_t(s.copy)+8){++skip;continue;}
#endif
        if(w(s.component,&s.original,8))++done;else ++skip;}
    if(skipped)*skipped=skip;
    return done;}

// ---- the body's stimulus ----
std::optional<std::array<uint8_t,ResourceSize>> timedResource(const std::array<uint8_t,ResourceSize>& res,uint64_t base,float seconds){
    uint64_t vt=0;std::memcpy(&vt,res.data(),8);if(vt!=base+VisualResourceVtable||!(seconds>0))return std::nullopt;
    auto c=res;std::memcpy(c.data()+ResourceDuration,&seconds,4);return c;}
unsigned markNodes(const Read& r,const Write& w,uint64_t base,uint64_t object,uint32_t id,unsigned* written){
    unsigned found=0,changed=0;const uint64_t mgr=q(r,base+AiManagerSlot);uint64_t p=mgr&&object?q(r,mgr+MgrStimHead):0;
    for(unsigned i=0;p&&i<MaxStims;++i){
        if(q(r,p+StimSource)==object){++found;uint32_t v=0;
            if(rd(r,p+StimId,v)&&(v&IdMask)!=id){const uint32_t nv=(v&~IdMask)|id;if(w(p+StimId,&nv,4))++changed;}}
        p=q(r,p+StimNext);}
    if(written)*written=changed;
    return found;}
uint64_t nodeResource(const Read& r,uint64_t base,uint64_t object){
    const uint64_t mgr=q(r,base+AiManagerSlot);uint64_t p=mgr&&object?q(r,mgr+MgrStimHead):0;
    for(unsigned i=0;p&&i<MaxStims;++i){
#ifndef MUTANT_PERCEPTION_NODE_ANY
        if(q(r,p+StimSource)==object)
#endif
            return q(r,p+StimResource);
        p=q(r,p+StimNext);}
    return 0;}
std::string stimJson(const StimState& s){
    return Obj().yes("on",s.on).num("body",s.body).hx("entity",s.entity).hx("object",s.object).hx("resource",s.resource).hx("id",s.id)
        .num("made",int64_t(s.made)).num("refused",int64_t(s.refused)).num("found",int64_t(s.found)).num("written",int64_t(s.written)).str("why",s.why).done();}
}
