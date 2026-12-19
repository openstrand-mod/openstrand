// Looks on character bodies (charlooks.h).
#include "charlooks.h"
#include "gamelayout.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <sstream>
#ifdef _WIN32
#include "codepins.h"
#include <stdexcept>
#endif
namespace mod::charlooks {
namespace {
bool q(const discovery::Sampler& s,uint64_t a,uint64_t& v){v=0;return a&&a<0x800000000000ULL&&s.read(a,&v,8);}
}
const char* exoText(Exo e){
    switch(e){case Exo::None:return "none";case Exo::Power:return "power";case Exo::AllTerrain:return "all-terrain";case Exo::Speed:return "speed";case Exo::Support:return "support";}
    return "?";}
std::optional<Exo> classify(const Pieces& p){
    if(!p.main&&!p.support)return Exo::None;
#ifndef MUTANT_CHARLOOKS_CLASSIFY_LOOSE
    if(p.main&&p.support)return std::nullopt;   // every piece shown: right after a load
#endif
    if(p.support)return Exo::Support;
    const int kinds=int(p.speed)+int(p.pile)+int(p.heavy);
#ifndef MUTANT_CHARLOOKS_CLASSIFY_LOOSE
    if(kinds!=1)return std::nullopt;
#else
    (void)kinds;
#endif
    if(p.heavy)return Exo::Power;
    if(p.pile)return Exo::AllTerrain;
    if(p.speed)return Exo::Speed;
    return std::nullopt;}
std::optional<Pieces> readPieces(const discovery::Sampler& s,uint64_t porter){
    uint64_t v=0;
    if(!q(s,porter,v)||v!=s.base+looks::PorterVtable)return std::nullopt;
    const uint64_t c=porter+PorterController;
    auto shown=[&](unsigned k,bool& out){uint64_t m=0;if(!s.read(c+ControllerMasks+8ull*k,&m,8))return false;out=!(m>>ReasonInventory&1);return true;};
    Pieces p;
    if(!shown(KeyMain,p.main)||!shown(KeySub,p.sub)||!shown(KeySpeed,p.speed)||!shown(KeyPile,p.pile)||!shown(KeyBattery,p.battery)||
       !shown(KeyHeavy,p.heavy)||!shown(KeyHeavyEmission,p.heavyEmission)||!shown(KeySupport,p.support)||!shown(KeySupportEmission,p.supportEmission))return std::nullopt;
    return p;}
bool hoodUp(uint32_t state){
#ifndef MUTANT_CHARLOOKS_HOOD_LOWERING
    return (state>=3&&state<=8)||state==10;
#else
    return state>=3&&state<=12;
#endif
}
std::optional<Hood> readHood(const discovery::Sampler& s,uint64_t porter){
    const uint64_t inv=looks::inventoryOf(s,porter);
    uint32_t state=0;uint8_t type=0;
    if(!inv||!s.read(inv+HoodState,&state,4)||!s.read(inv+HoodType,&type,1)||state>12||type>=HoodTypes)return std::nullopt;
    Hood h;h.up=hoodUp(state);h.type=type;return h;}
Exo ExoReader::update(const std::optional<Pieces>& p){
    if(!p){last_=Exo::None;return last_;}   // nothing read: the porter is gone or another one; nothing is worn that we know
    if(auto k=classify(*p))last_=*k;
#ifdef MUTANT_CHARLOOKS_UNKNOWN_DROPS
    else last_=Exo::None;
#endif
    return last_;}
void stamp(looks::Looks& l,Exo e,const std::optional<Hood>& h){
    l.skeleton=uint8_t(e);
    l.hood=h&&h->up;l.hoodType=h&&h->up?h->type:0;}
// ---- the receiver ----
BodyPlan planFor(const characters::Fit& fit,const looks::Looks& l){
    BodyPlan p;p.dress=l;
    p.dress.exos=looks::None;   // the porter suit's tint list never goes on another model
    // The suit colour goes on no character body: their models do not read the game's suit colour variable (live 2026-12-17, colour 2
    // set and read back on each: Fragile's porter suit, the Bridges porter and Sam's MULE suit kept their own colours, while the game's
    // own Sam and a Sam double turned red all over). The raised hood on the carrier is Sam's porter suit, which reads it: it takes the
    // body's colour (none), so it matches the suit under it (v0.4.2 coloured only the hood).
#ifndef MUTANT_CHARLOOKS_COLOUR_KEPT
    p.dress.suit=looks::None;
#else
    if(!fit.porter_suit)p.dress.suit=looks::None;
#endif
#ifndef MUTANT_CHARLOOKS_HOOD_SENT
    p.hoodSuit=p.dress.suit;
#else
    p.hoodSuit=l.suit;
#endif
    p.exo=l.skeleton<ExoTypes?Exo(l.skeleton):Exo::None;
#ifndef MUTANT_CHARLOOKS_HOOD_ANY
    p.hood=fit.porter_suit&&l.hood&&l.hoodType<HoodTypes;
#else
    p.hood=l.hood&&l.hoodType<HoodTypes;
#endif
    p.hoodType=p.hood?l.hoodType:0;
    p.hideCap=(fit.cover&characters::kCoverHats)!=0||p.hood;
#ifndef MUTANT_CHARLOOKS_GLASSES_KEPT
    p.hideGlasses=(fit.cover&characters::kCoverGlasses)!=0;
#endif
    // A hidden item is not coloured either (its copy may not be there to colour).
    if(p.hideCap)p.dress.cap=looks::None;
    if(p.hideGlasses){p.dress.lens[0]=p.dress.lens[1]=p.dress.frame[0]=p.dress.frame[1]=looks::None;}
    return p;}
// ---- the carrier's parts ----
namespace {
bool under(const Tree& t,unsigned part,unsigned top){
    for(int at=int(part),n=0;at>=0&&n<64;at=t.parent[size_t(at)],++n)if(unsigned(at)==top)return true;
    return false;}
constexpr unsigned SkeletonAll[]={PartMain,PartBattery,PartSub,PartSpeed,PartPile,PartHeavy,PartHeavySub,PartHeavyEmission,PartSupport,PartSupportEmission};
bool isSkeleton(unsigned p){return std::find(std::begin(SkeletonAll),std::end(SkeletonAll),p)!=std::end(SkeletonAll);}
}
std::string treeProblem(const Tree& t){
    if(t.parent.size()!=CarrierParts||t.shown.size()!=CarrierParts)return "it has "+std::to_string(t.parent.size())+" art parts, not the porter suit's "+std::to_string(CarrierParts);
    for(int p:t.parent)if(p<-1||p>=int(CarrierParts))return "a part's parent is not one of its parts";
    for(unsigned top:{PartSuit,PartContainer,PartHead})if(t.parent[top]!=-1)return "part "+std::to_string(top)+" is not at the top";
    const std::pair<unsigned,unsigned> links[]={{PartMain,PartContainer},{PartBattery,PartMain},{PartSub,PartMain},{PartSpeed,PartMain},{PartPile,PartMain},
        {PartHeavy,PartMain},{PartHeavyEmission,PartMain},{PartHeavySub,PartHeavy},{PartSupport,PartContainer},{PartSupportEmission,PartSupport}};
#ifndef MUTANT_CHARLOOKS_TREE_LOOSE
    for(auto [child,parent]:links)if(t.parent[child]!=int(parent))return "skeleton part "+std::to_string(child)+" is not under part "+std::to_string(parent);
#else
    (void)links;
#endif
    // no loops: every part reaches the top
    for(size_t i=0;i<CarrierParts;++i){int at=int(i),n=0;while(at>=0&&n<=int(CarrierParts)){at=t.parent[size_t(at)];++n;}if(at>=0)return "the parts loop";}
    return {};}
bool hoodFits(const Tree& t,uint8_t type){
    if(type>=HoodTypes||t.parent.size()!=CarrierParts)return false;
#ifndef MUTANT_CHARLOOKS_HOOD_UNCHECKED
    return under(t,HoodOnPart[type],PartHead);
#else
    return true;
#endif
}
std::vector<unsigned> skeletonParts(Exo e){
    switch(e){
    case Exo::Speed:return {PartMain,PartBattery,PartSub,PartSpeed};
    case Exo::AllTerrain:return {PartMain,PartBattery,PartSub,PartPile};
#ifndef MUTANT_CHARLOOKS_HEAVYSUB_LEFT
    case Exo::Power:return {PartMain,PartHeavy,PartHeavySub,PartHeavyEmission};
#else
    case Exo::Power:return {PartMain,PartHeavy,PartHeavyEmission};
#endif
    case Exo::Support:return {PartSupport,PartSupportEmission};
    case Exo::None:return {};}
    return {};}
std::vector<std::pair<unsigned,bool>> partsToSet(const Tree& t,Exo e,int hoodPart){
    std::vector<std::pair<unsigned,bool>> out;
    if(t.parent.size()!=CarrierParts||t.shown.size()!=CarrierParts)return out;
    std::set<unsigned> asked;for(unsigned p:skeletonParts(e))asked.insert(p);
    if(hoodPart>=0&&unsigned(hoodPart)<CarrierParts)asked.insert(unsigned(hoodPart));
    std::set<unsigned> on;   // the asked parts and the way up from each
    for(unsigned p:asked)for(int at=int(p),n=0;at>=0&&n<64;at=t.parent[size_t(at)],++n)on.insert(unsigned(at));
    std::vector<int> want(CarrierParts,-1);   // -1: left as it is
    for(unsigned p:on)want[p]=1;
    for(size_t i=0;i<CarrierParts;++i){
        const int parent=t.parent[i];
        if(on.count(unsigned(i)))continue;
        if(parent<0){want[i]=0;continue;}                                   // every other top-level part (the suit body 0, the head 52)
        const unsigned up=unsigned(parent);
#ifndef MUTANT_CHARLOOKS_SIBLINGS_KEPT
        if(on.count(up)&&!asked.count(up)){want[i]=0;continue;}             // another child on the way to an asked part (hair, face, other hoods)
#endif
        if(isSkeleton(unsigned(i))){want[i]=0;continue;}                    // a skeleton piece of another type
    }
    for(size_t i=0;i<CarrierParts;++i)if(want[i]>=0&&bool(want[i])!=bool(t.shown[i]))out.push_back({unsigned(i),want[i]==1});
    return out;}
// ---- the carriers' life ----
uint64_t Carriers::entity(uint64_t player) const {auto it=slots_.find(player);return it!=slots_.end()&&it->second.live?it->second.entity:0;}
uint64_t Carriers::shownEntity(uint64_t player) const {auto it=slots_.find(player);return it!=slots_.end()&&it->second.live&&it->second.visible?it->second.entity:0;}
void Carriers::remove(uint64_t player,Slot& s,const char* why){
#ifndef MUTANT_CHARLOOKS_REMOVE_POSED
    if(s.entity&&s.posed&&api_.unpose)api_.unpose(s.entity);   // out of the hook before the entity can be freed
#endif
    if(s.entity&&s.visible&&api_.visible&&api_.alive&&api_.alive(s.entity))api_.visible(s.entity,false);
    if(api_.end)api_.end(s.token,s.entity);
    ++n_.removed;
    say("CHARLOOKS carrier of player "+std::to_string(player)+" removed: "+why+"\n");}
void Carriers::clear(const char* why){
    for(auto& [p,s]:slots_)remove(p,s,why);
    slots_.clear();}
bool Carriers::setParts(uint64_t player,Slot& s,Exo e,int hoodPart){
    if(!api_.tree)return false;
    auto t=api_.tree(s.entity);
    if(!t||t->parent.size()!=CarrierParts)return false;
    const auto todo=partsToSet(*t,e,hoodPart);
    if(todo.empty())return true;
    unsigned made=0;
    for(auto [part,on]:todo)if(api_.setPart&&api_.setPart(s.entity,part,on))++made;
    n_.partsSet+=made;
    std::ostringstream o;o<<"CHARLOOKS carrier of player "<<player<<" parts: "<<made<<" of "<<todo.size()<<" set ("<<exoText(e)<<(hoodPart>=0?", hood part "+std::to_string(hoodPart):std::string())<<")\n";say(o.str());
    // Read back: the parts are set only when nothing differs any more.
    auto after=api_.tree(s.entity);
    return after&&partsToSet(*after,e,hoodPart).empty();}
void Carriers::tick(const CarrierContext& c,const std::vector<CarrierWant>& wants){
    const uint64_t dt=ticked_?std::min<uint64_t>(c.now>=lastNow_?c.now-lastNow_:0,5000):0;
    ticked_=true;lastNow_=c.now;
    if(c.world!=world_){
        if(!slots_.empty())say("CHARLOOKS forgot "+std::to_string(slots_.size())+" carriers: a new world\n");
        for(auto& [p,s]:slots_)if(s.posed&&api_.unpose)api_.unpose(s.entity);   // the hook lets go of the old world's models
        slots_.clear();failures_.clear();world_=c.world;
        if(api_.forgetWorld)api_.forgetWorld();}
    if(off_){if(!slots_.empty())clear("carriers are off");return;}
    std::map<uint64_t,const CarrierWant*> by;
    for(const auto& w:wants)if(w.body)by[w.player]=&w;
    // A carrier goes with its body (another body, none, an event) at once, and when it has not been wanted for LingerMs.
    for(auto it=slots_.begin();it!=slots_.end();){
        auto w=by.find(it->first);Slot& s=it->second;
        const char* why=nullptr;
        if(c.event)why="a cutscene or other event is on";
        else if(w==by.end())why="the player has no character body";
        else if(w->second->body!=s.body)why="the player has another body";
        else if(s.live&&api_.alive&&!api_.alive(s.entity)){++n_.lost;why="the game took it";}
        else{
            const bool wanted=w->second->exo!=Exo::None||w->second->hood;
            if(wanted)s.unwantedAt=0;
            else if(!s.unwantedAt)s.unwantedAt=c.now?c.now:1;
#ifndef MUTANT_CHARLOOKS_NO_LINGER
            if(s.unwantedAt&&c.now-s.unwantedAt>=LingerMs)why="no skeleton or hood for 10 s";
#else
            if(s.unwantedAt)why="no skeleton or hood";
#endif
        }
        if(why){remove(it->first,s,why);it=slots_.erase(it);}else ++it;}
    for(auto& [player,s]:slots_){
        const CarrierWant& w=*by[player];
        if(!s.live){
            if(!c.stopped)s.playedMs+=dt;
            uint64_t e=0;
            entityspawn::Poll p=entityspawn::Poll::Loading;
            if(!c.stopped)p=api_.poll?api_.poll(s.token,e):entityspawn::Poll::Failed;
            if(p==entityspawn::Poll::Loading&&s.playedMs<LoadMs)continue;
            if(p!=entityspawn::Poll::Ready){++failures_[player];remove(player,s,p==entityspawn::Poll::Failed?"the load failed":"the load timed out");s.token=0;s.entity=0;s.body=0;continue;}
            s.entity=e;std::string why;
            if(api_.visible)api_.visible(e,false);   // never a whole Sam for a frame
            if(!api_.accept||!api_.accept(e,why)){++n_.refused;off_=true;say("CHARLOOKS carrier refused ("+why+"): no carriers this session\n");continue;}
            if(api_.tree){auto t=api_.tree(e);const std::string bad=t?treeProblem(*t):std::string("its art parts do not read");
                if(!bad.empty()){++n_.refused;off_=true;say("CHARLOOKS carrier refused ("+bad+"): no carriers this session\n");continue;}
                s.tree=*t;}
            s.live=true;s.liveAt=c.now?c.now:1;++n_.live;
            say("CHARLOOKS carrier of player "+std::to_string(player)+" live in "+std::to_string(c.now-s.startedAt)+" ms\n");}
        if(!s.live)continue;
        const bool wanted=s.unwantedAt==0;
        int hoodPart=-1;
        if(w.hood&&s.tree){
            if(hoodFits(*s.tree,w.hoodType))hoodPart=int(HoodOnPart[w.hoodType]);
            else if(!s.hoodTold){s.hoodTold=true;say("CHARLOOKS carrier of player "+std::to_string(player)+": hood type "+std::to_string(w.hoodType)+"'s part is not under the head: no hood\n");}}
        const Exo exo=wanted?w.exo:Exo::None;
        if(!c.stopped&&w.shown&&wanted){
            if(exo!=s.exo||hoodPart!=s.hoodPart){s.partsOk=false;s.partsTryAt=0;}
            if(!s.partsOk&&c.now>=s.partsTryAt){s.partsOk=setParts(player,s,exo,hoodPart);s.exo=exo;s.hoodPart=hoodPart;s.partsTryAt=c.now+PartsRetryMs;}
            if(api_.place)api_.place(s.entity,w.at);
            const bool in=api_.pose&&api_.pose(player,s.entity);
            if(in&&!s.posed){s.posed=true;s.posedAt=c.now?c.now:1;s.writesAt=api_.writes?api_.writes(s.entity):0;}
            if(!in&&s.posed)s.posed=false;}
        // Shown only with its body, its parts set, three pose writes since it went into the hook, and the tint on (or 2 s).
        bool show=false;
        if(!c.stopped&&w.shown&&wanted&&s.partsOk&&s.posed){
            const uint64_t writes=api_.writes?api_.writes(s.entity):0;
#ifndef MUTANT_CHARLOOKS_SHOW_UNPOSED
            const bool posed=writes>=s.writesAt+WritesFirst;
#else
            const bool posed=true;
#endif
            const bool tinted=(api_.tinted&&api_.tinted(player,s.entity))||c.now>=s.liveAt+TintWaitMs;
            show=posed&&tinted;}
        if(c.stopped)continue;   // nothing changes while the game stands
        if(show!=s.visible){
            if(api_.visible)api_.visible(s.entity,show);
            s.visible=show;
            if(show){++n_.shown;say("CHARLOOKS carrier of player "+std::to_string(player)+" shown ("+exoText(s.exo)+(s.hoodPart>=0?", hood":"")+") "+std::to_string(c.now-s.liveAt)+" ms after it was live\n");}
            else say("CHARLOOKS carrier of player "+std::to_string(player)+" hidden\n");}
        if(!w.shown&&s.posed&&api_.unpose){api_.unpose(s.entity);s.posed=false;}}   // a hidden carrier is not posed
    for(auto it=slots_.begin();it!=slots_.end();)if(!it->second.token&&!it->second.entity)it=slots_.erase(it);else ++it;
    // New carriers: one per tick, not while stopped or in an event, a gap between, a few tries per player and world.
    if(c.stopped||c.event||c.now<nextBeginAt_||!api_.begin)return;
    for(const auto& w:wants){
        if(!w.body||!w.shown||slots_.count(w.player)||(w.exo==Exo::None&&!w.hood))continue;
        if(failures_[w.player]>=Tries)continue;
        puppet::Transform below=w.at;below.position[2]-=60;
        Slot s;s.body=w.body;s.startedAt=c.now;s.token=api_.begin(below);
        nextBeginAt_=c.now+GapMs;
        if(!s.token){++failures_[w.player];say("CHARLOOKS carrier of player "+std::to_string(w.player)+": the game would not start the load\n");break;}
        ++n_.begun;say("CHARLOOKS carrier of player "+std::to_string(w.player)+" begun ("+exoText(w.exo)+(w.hood?", hood":"")+")\n");
        slots_[w.player]=s;break;}}
// ---- the name tag ----
double tagHeight(const characters::Fit& fit,std::optional<double> headZ){
#ifndef MUTANT_CHARLOOKS_TAG_ANY_HEAD
    if(headZ&&std::isfinite(*headZ)&&*headZ>=HeadMin&&*headZ<=HeadMax)return *headZ+OverHead;
#else
    if(headZ)return *headZ+OverHead;
#endif
    return SamTag+fit.tag_height_mm/1000.0;}
uint64_t tagBody(uint64_t samBody,uint64_t characterBody){
#ifndef MUTANT_CHARLOOKS_TAG_ON_SAM
    if(characterBody)return characterBody;
#endif
    return samBody;}
void HeadHeight::feed(std::optional<double> z){
    if(!z||!std::isfinite(*z)||*z<HeadMin||*z>HeadMax)return;
#ifndef MUTANT_CHARLOOKS_HEAD_LATEST
    if(!z_||*z>*z_)z_=z;
#else
    z_=z;
#endif
}
std::optional<double> readHeadZ(const discovery::Sampler& s,uint64_t entity){
    namespace sm=game::SkinnedModel;
    uint64_t model=0,v=0,owner=0,matrices=0;int32_t k=0;
    if(!q(s,entity+game::Entity::Model,model)||!model||!q(s,model,v)||v!=s.base+SkinnedModelVtable||!q(s,model+game::EntityComponent::Owner,owner)||owner!=entity)return std::nullopt;
    if(!s.read(model+sm::PoseIndex,&k,4)||k<0||k>1)return std::nullopt;
    if(!q(s,model+sm::Poses+sm::PoseBytes*uint64_t(k)+sm::PoseMatrices,matrices)||!matrices)return std::nullopt;
    float m[16];
    if(!s.read(matrices+sm::MatrixBytes*HeadJoint,m,sizeof m))return std::nullopt;
    for(float f:m)if(!std::isfinite(f))return std::nullopt;
    return double(m[14]);}   // the translation row's z
std::optional<Tree> readTree(const discovery::Sampler& s,uint64_t e){
    uint64_t apd=0,v=0,owner=0,array=0;int32_t n=0;
    if(!q(s,e+EntityApd,apd)||!apd||!q(s,apd,v)||v!=s.base+ApdVtable||!q(s,apd+ApdOwner,owner)||owner!=e)return std::nullopt;
    if(!s.read(apd+ApdParts,&n,4)||n<=0||uint32_t(n)>MaxParts||!q(s,apd+ApdPartArray,array)||!array)return std::nullopt;
    std::vector<uint64_t> parts(static_cast<size_t>(n),0);
    if(!s.read(array,parts.data(),parts.size()*8))return std::nullopt;
    std::map<uint64_t,int> index;for(size_t i=0;i<parts.size();++i){if(!parts[i])return std::nullopt;index[parts[i]]=int(i);}
    Tree t;t.parent.resize(parts.size(),-1);t.shown.resize(parts.size(),false);
    for(size_t i=0;i<parts.size();++i){
        uint64_t up=0;uint8_t flags=0;
        if(!q(s,parts[i]+PartParent,up)||!s.read(parts[i]+PartFlags,&flags,1))return std::nullopt;
        auto it=index.find(up);t.parent[i]=it==index.end()?-1:it->second;t.shown[i]=flags&1;}
    return t;}
#ifdef _WIN32
PartsApi nativeParts(discovery::Sampler& s){
    // The Xbox build: the same setter (apd, on, index) with the part write moved into a helper it calls first, and the
    // bracket end with other saved registers.
    static const codepins::Table pins={
        {"part setter",PartSetterRva,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x30,0x0f,0xb6,0x41,0x38,0x0f,0xb6,0xf2},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x49,0x63,0xd8,0x0f,0xb6,0xf2,0x44,0x8b,0xc3}}}},
        {"model bracket",ModelBracketRva,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x79,0x48,0x48,0x8b,0xd9,0x8b,0xf2}},
        {"model bracket end",ModelBracketEndRva,{0x48,0x89,0x5c,0x24,0x10,0x57,0x48,0x83,0xec,0x60,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4},
            {{"xbox",{0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x60,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4}}}}};
    static codepins::Once checked;checked.require(s,pins,"carrier part calls");
    using SetFn=void(*)(uint64_t,uint64_t,int);using OpenFn=void(*)(uint64_t,uint32_t);using CloseFn=void(*)(uint64_t);
    auto setter=reinterpret_cast<SetFn>(s.base+PartSetterRva);auto open=reinterpret_cast<OpenFn>(s.base+ModelBracketRva);auto close=reinterpret_cast<CloseFn>(s.base+ModelBracketEndRva);
    auto* sp=&s;
    PartsApi a;
    a.tree=[sp](uint64_t e){return readTree(*sp,e);};
    a.set=[sp,setter,open,close](uint64_t e,unsigned part,bool on){
        uint64_t apd=0,v=0,owner=0,model=0,array=0,obj=0;int32_t n=0;uint8_t enabled=0;
        if(!q(*sp,e+EntityApd,apd)||!apd||!q(*sp,apd,v)||v!=sp->base+ApdVtable||!q(*sp,apd+ApdOwner,owner)||owner!=e)return false;
        if(!sp->read(apd+ApdEnabled,&enabled,1)||!enabled||!sp->read(apd+ApdParts,&n,4)||n<=0||part>=uint32_t(n)||!q(*sp,apd+ApdPartArray,array)||!array||!q(*sp,array+8ull*part,obj)||!obj)return false;
        if(!q(*sp,e+game::Entity::Model,model)||!model||!q(*sp,model,v)||v!=sp->base+SkinnedModelVtable||!q(*sp,model+game::EntityComponent::Owner,owner)||owner!=e)return false;
        open(model,1);setter(apd,on?1:0,int(part));close(model);
        return true;};
    return a;}
void nativeChecks(discovery::Sampler& s){
    // The Xbox build reads the same words with other registers: SetPartVisible keeps the bit in r10 and the part in rdi,
    // the inventory update has the controller in r14, the hood state machine has the inventory in rbp and loads the state
    // at its loop head (movsxd, before the same 13-case switch).
    static const codepins::Table pins={
        // SetPartVisible: k below 0x59, then reason r9b's bit in mask[k] at +0x348+8k.
        {"set part visible",0x26b4d80,{0x45,0x0f,0xb6,0xd9,0x4c,0x8b,0xd1,0x80,0xfa,0x59,0x0f,0x83,0xa3,0x00,0x00,0x00,0x41,0x0f,0xb6,0xc9,0xb8,0x01,0x00,0x00},
            {{"xbox",{0x40,0x53,0x41,0x0f,0xb6,0xd8,0x4c,0x8b,0xd9,0x80,0xfa,0x59,0x0f,0x83,0xc1,0x00,0x00,0x00,0x41,0x0f,0xb6,0xc9,0x41,0xba,0x01,0x00,0x00}}}},
        {"part mask",0x26b4e0c,{0x4b,0x8b,0x8c,0xca,0x48,0x03,0x00,0x00,0x45,0x84,0xc0,0x74},{{"xbox",{0x49,0x8b,0x84,0xfb,0x48,0x03,0x00,0x00,0x84,0xdb,0x74}}}},
        {"inventory mesh controller",0x2805d86,{0x4c,0x8d,0xa8,0x60,0x0a,0x00,0x00},{{"xbox",{0x4c,0x8d,0xb0,0x60,0x0a,0x00,0x00}}}},
        {"hood state",0x2812c5e,{0x8b,0x86,0x70,0x49,0x00,0x00},{{"xbox",{0x48,0x63,0x85,0x70,0x49,0x00,0x00}}}},
        {"hood type",0x2812b2b,{0x80,0xbe,0x88,0x4a,0x00,0x00,0x01},{{"xbox",{0x80,0xbd,0x88,0x4a,0x00,0x00,0x01}}}}};
    static codepins::Once checked;checked.require(s,pins,"character looks reads");}
#endif
}
