#include "gear.h"
#include "image.h"
#include "localplayer.h"
#include "../common/hash.h"
#include "codepins.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#ifdef _WIN32
#include <windows.h>
#endif
#include <cstring>
#include <map>
#include <memory>
#include <stdexcept>
namespace mod::gear {
namespace {
[[maybe_unused]] void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
bool q(const discovery::Sampler& s,uint64_t a,uint64_t& v){v=0;return a&&a<0x800000000000ULL&&s.read(a,&v,8);}
// A helper name: a NUL-terminated printable C string of 1..MaxHelper characters.
std::string name(const discovery::Sampler& s,uint64_t at){
    char text[MaxHelper+1]{};if(!at||at>=0x800000000000ULL||!s.read(at,text,sizeof text))return {};
    std::string out;
    for(char c:text){if(!c)return out;if(c<32||c>126)return {};out+=c;}
    return {};   // no terminator within MaxHelper
}
// One copy of the fields the walk uses (an entity: vtable, links, flags, mover; a mover: vtable, helper name): one read
// per entity instead of one per field (live 2026-11-09: about 9 reads a node, ~1000 a second with a full cargo stack).
// A block that cannot be copied whole (its end on an unreadable page) is read field by field as before.
struct Block {uint64_t at=0;bool whole=false;unsigned char bytes[EntityRotation+36]{};};   // up to the end of the world rotation (the pose rides in the same copy)
static_assert(Mover+8<=sizeof Block::bytes&&HelperName+8<=sizeof Block::bytes&&Flags+8<=sizeof Block::bytes,"block covers the fields");
bool load(const discovery::Sampler& s,uint64_t at,Block& b){
    b.at=at;
#ifndef MUTANT_GEAR_FIELDS
    b.whole=at&&at<0x800000000000ULL&&s.readOnce(at,b.bytes,sizeof b.bytes);
#endif
    return b.whole||(at&&at<0x800000000000ULL);
}
bool field(const discovery::Sampler& s,const Block& b,uint64_t offset,uint64_t& v){
    if(b.whole){std::memcpy(&v,b.bytes+offset,8);return true;}
    return q(s,b.at+offset,v);
}
// The helper name is static resource text: one copy (tearing cannot happen to it).
std::string helperName(const discovery::Sampler& s,uint64_t at){
    char text[MaxHelper+1]{};if(!at||at>=0x800000000000ULL||!s.readOnce(at,text,sizeof text))return name(s,at);
    std::string out;
    for(char c:text){if(!c)return out;if(c<32||c>126)return {};out+=c;}
    return {};
}
}
uint64_t bootsEntity(const discovery::Sampler& s,uint64_t porter){
    uint64_t inv=0,v=0,e=0,comp=0,parent=0,owner=0;
    if(!q(s,porter+PorterInventory,inv)||!inv||!q(s,inv,v)||v!=s.base+InventoryVtable)return 0;
    if(!q(s,inv+InventoryBoots,e)||!e||!q(s,inv+InventoryBootsComponent,comp)||!comp)return 0;
#ifndef MUTANT_GEAR_BOOTS_CHECKS
    if(!q(s,e,v)||v!=s.base+EntityVtable||!q(s,e+ParentOffset,parent)||parent!=porter)return 0;
    if(!q(s,comp,v)||v!=s.base+BootsComponentVtable||!q(s,comp+ComponentOwner,owner)||owner!=e)return 0;
#endif
    return e;
}
std::vector<Node> snapshot(const discovery::Sampler& s,uint64_t porter){
    std::vector<Node> out;
    struct Frame{Block block;int parent;unsigned depth;};
    // Depth first, parents before children, siblings in list order: a stack of (child, parent index).
    std::vector<Frame> todo;
    auto push=[&](const Block& from,int parent,unsigned depth){
        std::vector<Frame> kids;uint64_t c=0;if(!field(s,from,FirstChild,c))return;
        for(unsigned n=0;c&&n<MaxSiblings;++n){Frame f{{},parent,depth};if(!load(s,c,f.block))break;kids.push_back(f);
            if(!field(s,kids.back().block,NextSibling,c))break;}
        for(auto k=kids.rbegin();k!=kids.rend();++k)todo.push_back(*k);
    };
    Block root;if(!load(s,porter,root))return out;
    push(root,-1,1);
    while(!todo.empty()&&out.size()<MaxNodes){
        auto f=todo.back();todo.pop_back();
        Node n;n.entity=f.block.at;n.parent=f.parent;
        if(!field(s,f.block,0,n.vtable)||!field(s,f.block,Flags,n.flags))continue;
        uint64_t mover=0;Block m;
        if(field(s,f.block,Mover,mover)&&mover&&load(s,mover,m)&&field(s,m,0,n.moverVtable)){uint64_t text=0;if(field(s,m,HelperName,text))n.helper=helperName(s,text);}
        if(!n.helper.empty()){if(f.block.whole){std::memcpy(n.position.data(),f.block.bytes+EntityPosition,24);std::memcpy(n.rotation.data(),f.block.bytes+EntityRotation,36);n.posed=true;}
         else n.posed=s.read(n.entity+EntityPosition,n.position.data(),24)&&s.read(n.entity+EntityRotation,n.rotation.data(),36);}
        out.push_back(n);
        if(f.depth<MaxDepth)push(f.block,int(out.size()-1),f.depth+1);
    }
    return out;
}
std::optional<Mat44> helperOffset(const Node& ref,const Node& piece){
    if(!ref.posed||!piece.posed)return std::nullopt;
    for(auto x:ref.position)if(!std::isfinite(x))return std::nullopt;
    for(auto x:piece.position)if(!std::isfinite(x))return std::nullopt;
    for(unsigned i=0;i<9;++i)if(!std::isfinite(ref.rotation[i])||!std::isfinite(piece.rotation[i]))return std::nullopt;
    // The reference's rows must be a rotation (unit rows), or its frame means nothing.
    for(unsigned i=0;i<3;++i){double n=0;for(unsigned k=0;k<3;++k)n+=double(ref.rotation[3*i+k])*ref.rotation[3*i+k];if(n<0.9||n>1.1)return std::nullopt;}
    double d[3];double len=0;
    for(unsigned k=0;k<3;++k){d[k]=piece.position[k]-ref.position[k];len+=d[k]*d[k];}
#ifndef MUTANT_GEAR_LOCAL_FAR
    if(len>MaxLocalOffset*MaxLocalOffset)return std::nullopt;
#endif
    Mat44 m{};
    for(unsigned i=0;i<3;++i){
        for(unsigned j=0;j<3;++j){
#ifndef MUTANT_GEAR_LOCAL_ROTATION
            double r=0;for(unsigned k=0;k<3;++k)r+=double(piece.rotation[3*i+k])*ref.rotation[3*j+k];   // the piece's axis i in the reference's axes
            m[4*i+j]=float(r);
#else
            m[4*i+j]=i==j?1.f:0.f;
#endif
        }
#ifndef MUTANT_GEAR_LOCAL_WORLD
        double t=0;for(unsigned k=0;k<3;++k)t+=double(ref.rotation[3*i+k])*d[k];   // the offset along the reference's axis i
        m[12+i]=float(t);
#else
        m[12+i]=float(d[i]);
#endif
    }
    m[15]=1.f;
    return m;
}
Mat44 jointLocal(const Mat44& offset,const Mat44& joint){
    // The piece's own offset in its helper's frame, in front of the helper's matrix in the joint's frame: offset x joint,
    // rows, as the setter takes a placement (live 2026-12-16: with gameLocal's negation the baby stood mirrored through
    // the pod's helper, 160 mm the other way from where the porter's own stands).
#ifndef MUTANT_GEAR_JOINT_LOCAL_NEGATED
    const Mat44& a=offset;Mat44 out{};
#else
    const Mat44 a=gameLocal(offset);Mat44 out{};
#endif
    for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j){double v=0;for(unsigned k=0;k<4;++k)v+=double(a[4*i+k])*joint[4*k+j];out[4*i+j]=float(v);}
    return out;
}
Mat44 scaledOffset(const Mat44& offset,float scale){
    Mat44 m=offset;
#ifndef MUTANT_GEAR_OFFSET_SCALE
    for(unsigned i=12;i<15;++i)m[i]*=scale;
#else
    (void)scale;
#endif
    return m;
}
Mat44 gameLocal(const Mat44& offset){
    Mat44 m=offset;
#ifndef MUTANT_GEAR_LOCAL_SIGN
    for(unsigned i=12;i<15;++i)m[i]=-m[i];
#endif
    return m;
}
Mat44 samLocal(const Mat44& offset){
#ifndef MUTANT_GEAR_SAM_LOCAL_NEGATED
    return offset;
#else
    return gameLocal(offset);
#endif
}
namespace {
// The plain-mover entity of the same helper that stands where the helper is: the reference for a customized mover's offset.
const Node* referenceOn(const std::vector<Node>& nodes,const Node& piece,mod::ImageBase image){
    for(auto& o:nodes)if(&o!=&piece&&o.parent<0&&o.helper==piece.helper&&o.moverVtable==image+HelperMoverVtable&&(o.flags&FlagVisible))return &o;
    return nullptr;
}
std::optional<Mat44> localOf(const std::vector<Node>& nodes,const Node& n,mod::ImageBase image){
    if(n.moverVtable!=image+BackpackMoverVtable)return std::nullopt;
    auto* ref=referenceOn(nodes,n,image);
    return ref?helperOffset(*ref,n):std::nullopt;
}
}
std::vector<Piece> plan(const std::vector<Node>& nodes,mod::ImageBase image){
    std::vector<Piece> out;std::map<int,int> copied;   // node index -> plan index
    for(int i=0;i<int(nodes.size())&&out.size()<MaxPieces;++i){
        auto& n=nodes[i];
        bool kind=n.vtable==image+EntityVtable||n.vtable==image+BackpackVtable;
#ifdef MUTANT_GEAR_CARGO
        kind=true;
#endif
        bool mover=n.moverVtable==image+HelperMoverVtable||n.moverVtable==image+BackpackMoverVtable;
#ifndef MUTANT_GEAR_HIDDEN
        bool shown=n.flags&FlagVisible;
#else
        bool shown=true;
#endif
        auto parent=copied.find(n.parent);
        // Only the porter's own children: a copy made from a piece's resource brings that resource's children with it
        // (live 2026-11-08: the backpack brings its pouches), so a nested piece would be there twice.
#ifndef MUTANT_GEAR_NESTED
        bool rooted=n.parent<0;
#else
        bool rooted=n.parent<0||parent!=copied.end();
#endif
        if(!kind||!mover||!shown||n.helper.empty()||!rooted)continue;
        copied[i]=int(out.size());out.push_back({n.entity,n.parent<0||parent==copied.end()?-1:parent->second,n.helper,localOf(nodes,n,image)});
    }
    return out;
}
EmptyCarrier::EmptyCarrier(){
#ifndef MUTANT_GEAR_SLOTS
    int32_t count=int32_t(CarrierSlotTypes);
#else
    int32_t count=int32_t(CarrierSlotTypes)-1;
#endif
    uint64_t array=reinterpret_cast<uint64_t>(slots);
    std::memcpy(carrier+0x10,&count,4);std::memcpy(carrier+0x18,&array,8);
    for(unsigned i=0;i<CarrierSlotTypes;++i){slot[i][1]=uint8_t(i);slots[i]=reinterpret_cast<uint64_t>(slot[i]);}
    static_assert(CarrierLock+LockSize<=sizeof carrier&&SlotLock+LockSize<=sizeof slot[0],"lock outside the carrier memory");
#ifdef _WIN32
    static_assert(sizeof(CRITICAL_SECTION)==LockSize,"CRITICAL_SECTION size");
#ifndef MUTANT_GEAR_LOCKS
    InitializeCriticalSection(reinterpret_cast<CRITICAL_SECTION*>(carrier+CarrierLock));
    for(auto& s:slot)InitializeCriticalSection(reinterpret_cast<CRITICAL_SECTION*>(s+SlotLock));
#endif
#endif
}
uint64_t carrierComponent(const discovery::Sampler& s,uint64_t entity){
    uint32_t n=0;uint64_t array=0;
    if(!entity||!s.read(entity+ComponentCount,&n,4)||!q(s,entity+ComponentArray,array)||!array)return 0;
    for(uint32_t i=0;i<n&&i<MaxComponents;++i){uint64_t c=0,v=0;
        if(q(s,array+8*i,c)&&c&&q(s,c,v)&&v==s.base+CarrierComponentVtable)return c;}
    return 0;
}
uint32_t helperHash(const std::string& s){return common::fnv1a32(s);}
namespace {
bool copyable(const Node& n,mod::ImageBase image){
    bool kind=n.vtable==image+EntityVtable||n.vtable==image+BackpackVtable;
    bool mover=n.moverVtable==image+HelperMoverVtable||n.moverVtable==image+BackpackMoverVtable;
    return kind&&mover&&!n.helper.empty()&&n.parent<0;
}
uint8_t ordinalOf(const std::vector<Node>& nodes,size_t i){
    unsigned k=0;for(size_t j=0;j<i;++j)k+=nodes[j].parent<0&&nodes[j].helper==nodes[i].helper;return uint8_t(std::min(k,15u));
}
uint64_t bits(uint64_t v,unsigned at,unsigned n){return v>>at&((1ull<<n)-1);}
}
WornSet worn(const std::vector<Node>& nodes,mod::ImageBase image){
    WornSet out;
    for(auto& p:plan(nodes,image))for(size_t i=0;i<nodes.size();++i)if(nodes[i].entity==p.source){out.push_back({helperHash(p.helper),ordinalOf(nodes,i)});break;}
    return out;
}
std::vector<uint64_t> wornSources(const std::vector<Node>& nodes,mod::ImageBase image){
    std::vector<uint64_t> out;
    for(auto& p:plan(nodes,image))out.push_back(p.source);
    return out;
}
uint64_t sourceFor(const std::vector<Node>& nodes,mod::ImageBase image,const Worn& id){
    for(size_t i=0;i<nodes.size();++i){
        if(!copyable(nodes[i],image))continue;
#ifndef MUTANT_GEAR_SOURCE_ORDINAL
        if(helperHash(nodes[i].helper)==id.helper&&ordinalOf(nodes,i)==id.ordinal)return nodes[i].entity;
#else
        if(helperHash(nodes[i].helper)==id.helper)return nodes[i].entity;
#endif
    }
    return 0;
}
namespace {
// The porter's weapon entities: his direct children of DSWeaponEntity's class, shown or hidden, in list order.
std::vector<size_t> weaponNodes(const std::vector<Node>& nodes,mod::ImageBase image){
    std::vector<size_t> out;
    for(size_t i=0;i<nodes.size();++i){
#ifndef MUTANT_GEAR_WEAPON_KIND
        bool weapon=nodes[i].vtable==image+WeaponVtable;
#else
        bool weapon=true;
#endif
        if(weapon&&nodes[i].parent<0)out.push_back(i);}
    return out;
}
}
size_t weapons(const std::vector<Node>& nodes,mod::ImageBase image){return weaponNodes(nodes,image).size();}
std::vector<Piece> planFor(const std::vector<Node>& nodes,mod::ImageBase image,const WornSet& set,const std::string& weaponAt){
    std::vector<Piece> out;
    for(size_t i=0;i<nodes.size()&&out.size()<MaxPieces;++i){
        auto& n=nodes[i];if(!copyable(n,image))continue;
#ifndef MUTANT_GEAR_ORDINAL
        Worn id{helperHash(n.helper),ordinalOf(nodes,i)};
#else
        Worn id{helperHash(n.helper),0};
#endif
        if(std::find(set.begin(),set.end(),id)!=set.end())out.push_back({n.entity,-1,n.helper,localOf(nodes,n,image)});
    }
    // A weapon (after the gear, so the backpack is made first): the chosen one of this porter's weapon entities, hung
    // at the configured helper, or where his own hangs. Off (no helper configured): ignored.
#ifndef MUTANT_GEAR_WEAPON_OFF
    if(weaponAt.empty())return out;
#endif
    auto armed=weaponNodes(nodes,image);
    for(auto& w:set){
        if(w.helper!=WeaponHash||armed.empty()||out.size()>=MaxPieces)continue;
        auto& n=nodes[armed[w.ordinal%armed.size()]];
        std::string at=weaponAt==WeaponHolster||weaponAt.empty()?n.helper:weaponAt;
        // His own helper is taken only from the plain helper mover the weapon system sets (0x2911300).
        if(weaponAt==WeaponHolster&&n.moverVtable!=image+HelperMoverVtable)at.clear();
        if(!at.empty())out.push_back({n.entity,-1,at});
        break;   // one weapon a body
    }
    return out;
}
std::vector<ds::CargoEvent> encode(const WornSet& set,uint16_t generation){
    std::vector<ds::CargoEvent> out;size_t total=std::min<size_t>(set.size(),MaxPieces);
    auto base=[&](size_t index){return uint64_t(index)|uint64_t(total)<<5|uint64_t(generation)<<16;};
    if(!total){ds::CargoEvent e;e.type=GearWireType;e.ref=base(0);out.push_back(e);return out;}
    for(size_t i=0;i<total;++i){ds::CargoEvent e;e.type=GearWireType;e.item=set[i].helper;e.ref=base(i)|uint64_t(set[i].ordinal&15)<<10;out.push_back(e);}
    return out;
}
std::optional<WornSet> WornReceiver::feed(const ds::CargoEvent& e){
    if(e.type!=GearWireType||e.ref>>32){reset();return std::nullopt;}
    auto index=uint8_t(bits(e.ref,0,5)),total=uint8_t(bits(e.ref,5,5));auto generation=uint16_t(bits(e.ref,16,16));
    if(total>MaxPieces||(total&&index>=total)){reset();return std::nullopt;}
    if(!total){reset();return WornSet{};}
    if(index==0){pending_.clear();active_=true;generation_=generation;total_=total;}
#ifndef MUTANT_GEAR_MIXED
    else if(!active_||generation!=generation_||total!=total_||index!=pending_.size()){reset();return std::nullopt;}
#endif
    pending_.push_back({e.item,uint8_t(bits(e.ref,10,4))});
    if(pending_.size()<total_)return std::nullopt;
    WornSet done;done.swap(pending_);active_=false;return done;
}
std::vector<ds::CargoEvent> WornSender::observe(const std::optional<WornSet>& read,bool connected,uint64_t now){
    if(read&&(!haveCandidate_||*read!=candidate_)){candidate_=*read;since_=now;haveCandidate_=true;}
    if(!connected){wasConnected_=false;return {};}
    if(!wasConnected_)resend_=true;
    wasConnected_=true;
    if(!haveCandidate_||now-since_<Stable)return {};
    bool changed=!haveSent_||candidate_!=sent_;
#ifndef MUTANT_GEAR_RESEND
    if(!resend_&&(!changed||(haveSent_&&now-lastSend_<MinGap)))return {};
#else
    if(!changed||(haveSent_&&now-lastSend_<MinGap))return {};
#endif
    resend_=false;sent_=candidate_;haveSent_=true;lastSend_=now;
    return encode(sent_,++generation_);
}
std::vector<std::pair<uint64_t,uint64_t>> Mirror::copies() const {
    std::vector<std::pair<uint64_t,uint64_t>> out;
    for(size_t i=0;i<pieces_.size()&&i<made_.size();++i)if(made_[i].entity)out.push_back({pieces_[i].source,made_[i].entity});
    return out;
}
size_t Mirror::made() const {size_t n=0;for(auto& m:made_)n+=m.entity!=0;return n;}
bool sourceWorn(const discovery::Sampler& s,uint64_t porter,uint64_t entity){
    uint64_t vtable=0,parent=0;
    if(!porter||!q(s,entity,vtable)||!q(s,entity+ParentOffset,parent))return false;
#ifdef MUTANT_GEAR_SOURCE_ANY
    parent=porter;
#endif
    return parent==porter&&(vtable==s.base+EntityVtable||vtable==s.base+BackpackVtable||vtable==s.base+WeaponVtable);
}
void Mirror::removeCopies(){
    unsigned removed=0;
    // A plan lists a parent before its children, so the copies leave in the opposite order: children first.
#ifndef MUTANT_GEAR_REMOVE_ORDER
    for(size_t i=made_.size();i-->0;){auto& m=made_[i];
#else
    for(size_t i=0;i<made_.size();++i){auto& m=made_[i];
#endif
        if(m.entity&&api_.alive(m.entity)){api_.remove(m.entity);++removed;}}
    if(body_&&!made_.empty())log_("GEAR removed "+std::to_string(removed)+" pieces\n");
    made_.clear();
}
void Mirror::clear(){
    removeCopies();pieces_.clear();body_=0;next_=0;candidate_.clear();stable_=0;unplaced_.clear();
}
void Mirror::tick(uint64_t body,uint64_t world,const std::function<std::vector<Piece>()>& pieces,const puppet::Transform& at,bool shown,unsigned* budget){
    if(world!=world_){
        // The old world's entities went with it: forget the copies without touching them.
        if(world_&&made())log_("GEAR new world: "+std::to_string(made())+" old pieces forgotten\n");
#ifndef MUTANT_GEAR_STALE_WORLD
        made_.clear();pieces_.clear();body_=0;next_=0;candidate_.clear();stable_=0;
#endif
        world_=world;failures_=0;
    }
    if(stopped_)return;
    if(body!=body_&&body_)clear();
    if(!body)return;
    // A piece is the same piece while it hangs on the same helper. What the partner wears travels as helpers; the
    // resource is only this porter's own piece on that helper, taken as the model. The game hands this porter's gear
    // out as other entities, in another order, and for a while as another resource (the cuff link while he uses a
    // terminal): none of that changes what the partner wears, and a copy must not be made again for it (live: the
    // cuff's copy replaced right after an order was taken left a drawable behind in the game's culling tree, which
    // crashed the game one time in four; game_offsets.md, "Culling job and a drawable that left the tree").
    auto keysOf=[&](const std::vector<Piece>& plan){std::vector<std::pair<std::string,uint64_t>> k;
#ifndef MUTANT_GEAR_RESOURCE
        for(auto& p:plan)k.emplace_back(p.helper,0);
#else
        for(auto& p:plan)k.emplace_back(p.helper,api_.resource(p.source));
#endif
        return k;};
    auto flat=[](const std::vector<Piece>& plan){for(auto& p:plan)if(p.parent!=-1)return false;return true;};
    auto adopt=[&](std::vector<Piece> plan){
        pieces_=std::move(plan);keys_=keysOf(pieces_);next_=0;replan_=false;made_.assign(pieces_.size(),{});candidate_.clear();stable_=0;ticks_=0;
        std::string names;for(size_t i=0;i<pieces_.size()&&i<8;++i)names+=(i?",":" (")+pieces_[i].helper;
        if(pieces_.size()>8)names+=",...";
        if(!names.empty())names+=")";
        log_("GEAR plan: "+std::to_string(pieces_.size())+" pieces"+names+"\n");
    };
    // A new body: nothing is made until the porter's visible gear has held still for StableChecks reads.
    if(!body_){body_=body;pieces_.clear();made_.clear();next_=0;candidate_.clear();stable_=0;ticks_=CheckEvery-1;}
    else if(!hold_&&next_>=pieces_.size()&&shown&&++ticks_>=CheckEvery){
        ticks_=0;auto now=pieces();
        bool same=now==pieces_;
        if(!same&&!now.empty()&&now.size()==pieces_.size()&&flat(now)&&flat(pieces_)){
            auto a=keysOf(now),b=keys_;std::sort(a.begin(),a.end());std::sort(b.begin(),b.end());same=a==b;
        }
        if(replan_&&!now.empty())same=false;   // a source was gone when its copy was due: the plan is taken again
        // The same plan with a moved offset (the porter's baby sways on its mover): the copies follow it.
#ifndef MUTANT_GEAR_LOCAL_REFRESH
        if(now==pieces_&&made_.size()==now.size())for(size_t i=0;i<now.size();++i){
            auto& m=made_[i];if(!m.entity||!now[i].local||!api_.localMatrix||!api_.alive(m.entity))continue;
            bool moved=!m.local;if(m.local)for(unsigned k=0;k<16;++k)moved=moved||std::fabs((*m.local)[k]-(*now[i].local)[k])>0.005f;
            if(moved){
                // A copy hung on a joint keeps its joint matrix: the offset goes in front of it (the offset in the helper's frame).
                if(m.joint&&api_.rawLocal)api_.rawLocal(m.entity,jointLocal(scaledOffset(*now[i].local,m.scale),*m.joint));
                else if(m.ownHelper&&api_.rawLocal)api_.rawLocal(m.entity,scaledOffset(*now[i].local,m.scale));
                else if(!m.joint)api_.localMatrix(m.entity,*now[i].local);
                m.local=now[i].local;}
        }
#endif
        if(same||now.empty()){candidate_.clear();stable_=0;}
        else{
            if(now==candidate_)++stable_;else{candidate_=now;stable_=1;}
#ifndef MUTANT_GEAR_FLICKER
#ifndef MUTANT_GEAR_CALM_ALWAYS
            if(stable_>=(calm_&&pieces_.empty()?1u:StableChecks))
#else
            if(stable_>=(calm_?1u:StableChecks))
#endif
#endif
            {
#ifndef MUTANT_GEAR_REBUILD
                if(!pieces_.empty()&&flat(now)&&flat(pieces_)&&made_.size()==keys_.size()){
                    // Only the difference: copies whose piece is still worn stay, the others go, new ones are made.
                    auto keys=keysOf(now);std::vector<Made> next(now.size());std::vector<bool> used(made_.size(),false);unsigned kept=0,removed=0;
                    for(size_t i=0;i<now.size();++i)for(size_t j=0;j<made_.size();++j)
                        if(!used[j]&&made_[j].entity&&keys_[j]==keys[i]&&api_.alive(made_[j].entity)){next[i]=made_[j];used[j]=true;++kept;break;}
                    std::string gone,fresh;char hex[40];
                    for(size_t j=0;j<made_.size();++j)if(!used[j]&&made_[j].entity&&api_.alive(made_[j].entity)){
                        std::snprintf(hex,sizeof hex," (0x%llx)",static_cast<unsigned long long>(made_[j].entity));gone+=" "+keys_[j].first+hex;api_.remove(made_[j].entity);++removed;}
                    for(size_t i=0;i<now.size();++i)if(!next[i].entity)fresh+=" "+keys[i].first;
                    log_("GEAR the porter's gear changed: "+std::to_string(kept)+" pieces kept, "+std::to_string(removed)+" removed"+(gone.empty()?"":":"+gone)+(fresh.empty()?"":"; to make:"+fresh)+"\n");
                    pieces_=std::move(now);keys_=std::move(keys);made_=std::move(next);next_=0;replan_=false;candidate_.clear();stable_=0;ticks_=0;
                }else
#endif
                {if(!pieces_.empty())log_("GEAR the porter's gear changed\n");removeCopies();adopt(std::move(now));}
            }
        }
    }
#ifndef MUTANT_GEAR_HOLD
    if(!hold_)
#endif
    for(unsigned k=0;k<PerTick&&next_<pieces_.size()&&failures_<MaxFailures;++k,++next_){
        auto& p=pieces_[next_];
        if(made_[next_].entity)continue;   // kept from before the change
        uint64_t parent=p.parent<0?body:made_.at(size_t(p.parent)).entity;
        if(!parent)continue;   // its parent was not made
#ifndef MUTANT_GEAR_STALE_SOURCE
        if(api_.sourceValid&&!api_.sourceValid(p.source,world_)){
            // The game replaced this gear entity since the plan was taken: nothing is read through it. The piece waits
            // for the next plan (taken again, kept copies stay).
            log_("GEAR skipped "+p.helper+": its source is gone\n");replan_=true;ticks_=CheckEvery-1;continue;}
#endif
        // Where it hangs on this body: Sam's helper, or what the body's places say (a character body: its own helper, a joint
        // with Sam's matrix, or nowhere). A piece with no place is not made at all.
        std::string hang=p.helper;std::optional<Mat44> joint;bool ownHelper=false;float scale=1.f;
        if(places_&&p.parent<0){
            auto place=places_(p.helper);
#ifndef MUTANT_GEAR_PLACE_MISSING_MADE
            if(!place){if(unplaced_.insert(p.helper).second)log_("GEAR "+p.helper+": this body has no place for it (not drawn)\n");continue;}
#else
            if(!place)place=Place{p.helper,std::nullopt};
#endif
#ifndef MUTANT_GEAR_PLACE_IGNORED
            hang=place->at;joint=place->local;ownHelper=place->ownHelper;scale=place->scale;
#endif
        }
        uint64_t resource=api_.resource(p.source);
        if(!resource){log_("GEAR skipped "+p.helper+": no resource\n");continue;}
#ifndef MUTANT_GEAR_SET_BUDGET
        if(budget){if(!*budget)break;--*budget;}   // this piece waits for a later tick (next_ stays on it)
#else
        (void)budget;
#endif
        uint64_t e=api_.create(resource,at);
        if(!e){++failures_;log_("GEAR refused "+p.helper+(failures_>=MaxFailures?" (giving up)\n":"\n"));continue;}
        api_.attach(e,parent,hang);
        api_.visible(e,shown);made_[next_]={e,shown,{},joint};
        made_[next_].ownHelper=ownHelper;made_[next_].scale=scale;
        if(joint&&api_.rawLocal){
            api_.rawLocal(e,p.local?jointLocal(scaledOffset(*p.local,scale),*joint):*joint);made_[next_].local=p.local;
            if(hang!=p.helper)log_("GEAR "+p.helper+" hung on "+hang+" ("+std::to_string(int((*joint)[12]*1000))+","+std::to_string(int((*joint)[13]*1000))+","+std::to_string(int((*joint)[14]*1000))+" mm from it)\n");}
#ifndef MUTANT_GEAR_OWN_RAW
        else if(p.local&&ownHelper&&api_.rawLocal){api_.rawLocal(e,scaledOffset(*p.local,scale));made_[next_].local=p.local;
            log_("GEAR "+p.helper+" placed on the body's own helper by the porter's own offset ("+std::to_string(int((*p.local)[12]*scale*1000))+","+std::to_string(int((*p.local)[13]*scale*1000))+","+std::to_string(int((*p.local)[14]*scale*1000))+" mm in the helper's frame)\n");}
#endif
#ifndef MUTANT_GEAR_LOCAL_SKIP
        else if(p.local&&api_.localMatrix){api_.localMatrix(e,*p.local);made_[next_].local=p.local;
            log_("GEAR "+p.helper+" placed by the porter's own offset ("+std::to_string(int((*p.local)[12]*1000))+","+std::to_string(int((*p.local)[13]*1000))+","+std::to_string(int((*p.local)[14]*1000))+" mm in the helper's frame)\n");}
#endif
        if(next_+1==pieces_.size())log_("GEAR "+std::to_string(made())+" pieces on the body\n");
    }
    for(auto& m:made_)if(m.entity&&m.shown!=shown){
#ifndef MUTANT_GEAR_VISIBILITY
        api_.visible(m.entity,shown);
#endif
        m.shown=shown;
    }
}
void Mirrors::remove(uint64_t key,uint64_t world){
    auto it=mirrors_.find(key);if(it==mirrors_.end())return;
    it->second->tick(0,world,[]{return std::vector<Piece>{};},{},false);mirrors_.erase(it);
}
void Mirrors::clear(){for(auto& [key,m]:mirrors_)m->clear();mirrors_.clear();}
void Mirrors::removeBody(uint64_t body,uint64_t world){
    if(!body)return;
#ifndef MUTANT_GEAR_BODY_KEPT
    for(auto& [key,m]:mirrors_)if(m->body()==body)m->tick(0,world,[]{return std::vector<Piece>{};},{},false);
#else
    (void)world;
#endif
}
void Mirrors::tick(uint64_t world,const std::vector<Wearer>& wearers){
    ++tick_;
    if(world!=sharedWorld_){sharedWorld_=world;haveShared_=false;}   // a reading of another world's porter says nothing
    const std::function<std::vector<Piece>()> none=[]{return std::vector<Piece>{};};
    // A key that is no longer listed: as a body that went (a new world's copies are forgotten, never touched).
#ifndef MUTANT_GEAR_SET_KEEP
    for(auto it=mirrors_.begin();it!=mirrors_.end();){
        bool listed=std::any_of(wearers.begin(),wearers.end(),[&](const Wearer& w){return w.key==it->first;});
        if(listed){++it;continue;}
        it->second->tick(0,world,none,{},false);it=mirrors_.erase(it);
    }
#endif
    unsigned budget=PerTick;
    for(size_t i=0;i<wearers.size();++i){
#ifndef MUTANT_GEAR_SET_MIX
        const Wearer& w=wearers[i];
#else
        Wearer mixed=wearers[i];mixed.body=wearers.front().body;mixed.worn=wearers.front().worn;const Wearer& w=mixed;
#endif
        auto it=mirrors_.find(w.key);
        if(it==mirrors_.end()){
            auto key=w.key;auto log=log_;
            it=mirrors_.emplace(key,std::make_unique<Mirror>(api_,[key,log](const std::string& row){
                if(!log)return;
                log(key&&row.rfind("GEAR ",0)==0?"GEAR player "+std::to_string(key)+" "+row.substr(5):row);})).first;
        }
        auto& mirror=*it->second;
        if(!w.body){mirror.tick(0,world,none,{},false);continue;}
        auto site=look_?look_(w.body):std::optional<Site>{};
#ifndef MUTANT_GEAR_SET_SITE
        if(!site)continue;   // never make pieces at an unreadable place
#else
        if(!site)site=Site{true,{}};
#endif
        auto pieces=[&]{
            bool fresh=w.key==0;
#ifdef MUTANT_GEAR_SET_READS
            fresh=true;
#endif
            if(fresh||!haveShared_||tick_-sharedAt_>=ReadEvery){shared_=nodes_?nodes_():std::vector<Node>{};sharedAt_=tick_;haveShared_=true;++reads_;}
            if(w.worn){
                // A set that asks for a weapon this porter cannot lend: said once (a live run must know why none shows).
                if(!weaponAt_.empty()&&!unarmedNoted_&&std::any_of(w.worn->begin(),w.worn->end(),[](const Worn& x){return x.helper==WeaponHash;})&&!weapons(shared_,image_)){
                    unarmedNoted_=true;if(log_)log_("GEAR a player shows a weapon, and this porter has none to copy it from\n");}
                return planFor(shared_,image_,*w.worn,weaponAt_);}
#ifndef MUTANT_GEAR_SET_LOCAL
            if(!w.local)return std::vector<Piece>{};
#endif
            return plan(shared_,image_);};
        mirror.hold(hold_);mirror.calm(calm_);mirror.places(w.places);
        mirror.tick(w.body,world,pieces,site->at,site->shown,&budget);
    }
}
const codepins::Table& backpackCalls(){
    static const codepins::Table calls={
        // The weak link's unlink and link (the pinned setter 373fa50 calls them on porter+648; the Xbox compile's
        // backpack init does the same inline with its pair of them, 196b230 and 196b1b0).
        {"backpack unlink",0x191c810,{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0x48,0x8b,0x09,0x48,0x85,0xc9,0x0f,0x84,0x8d,0,0,0,0x33,0xc0,0x48,0x89,0x5c,0x24,0x30,
                0xf2,0x48,0x0f,0x38,0xf1,0xc1,0x83,0xe0,0x3f,0xc1,0xe0,0x06,0x8b,0xd8,0x48,0x8d},
            {{"xbox",{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0x48,0x8b,0x09,0x48,0x85,0xc9,0x0f,0x84,0x8f,0,0,0,0x33,0xc0,0x48,0x89,0x5c,0x24,0x38,
                0xf2,0x48,0x0f,0x38,0xf1,0xc1,0x83,0xe0,0x3f,0xc1,0xe0,0x06,0x8b,0xd8,0x48,0x8d}}}},
        {"backpack link",0x191c790,{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0x48,0x8b,0x09,0x48,0x85,0xc9,0x74,0x58,0x33,0xc0,0x48,0x89,0x5c,0x24,0x30,
                0xf2,0x48,0x0f,0x38,0xf1,0xc1,0x83,0xe0,0x3f,0xc1,0xe0,0x06,0x8b,0xd8,0x48,0x8d},
            {{"xbox",{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0x48,0x8b,0x09,0x48,0x85,0xc9,0x74,0x5a,0x33,0xc0,0x48,0x89,0x5c,0x24,0x38,
                0xf2,0x48,0x0f,0x38,0xf1,0xc1,0x83,0xe0,0x3f,0xc1,0xe0,0x06,0x8b,0xd8,0x48,0x8d}}}},
        // Register a name on the local player (name, child, replace); the pinned bytes run to its call of the locked
        // register 23c3640. Xbox: the player lookup and the locked register inlined (player +148 lock, +138 map, the
        // replace flag tested before the lock).
        {"backpack name add",0x283af00,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xfa,0x8b,0xf1,0x48,0x8b,0x0d,0x4d,0xc6,0x38,0x05,
                0x33,0xd2,0x41,0x0f,0xb6,0xd8,0xe8,0x8a,0xb1,0xb8,0xff,0x48,0x85,0xc0,0x74,0x11,0x44,0x0f,0xb6,0xcb,0x4c,0x8b,0xc7,0x8b,0xd6,0x48,0x8b,0xc8,0xe8,0x04,0x87,0xb8,0xff},
            {{"xbox",{0x40,0x55,0x48,0x83,0xec,0x60,0x48,0x8b,0x05,0xc3,0xd4,0x00,0x02,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x58,0x48,0x8b,0x05,0xe4,0x9d,0xbd,0x02,
                0x8b,0xe9,0x4c,0x8b,0x48,0x40,0x48,0x63,0x40,0x38,0x4d,0x8d,0x14,0xc1,0x4d,0x3b,0xca,0x0f,0x84,0x09,0x01,0,0,0x48,0x89,0x5c,0x24,0x78,
                0x0f,0x1f,0x84,0,0,0,0,0,0x49,0x8b,0x19,0x83,0xbb,0x88,0,0,0,0,0x74,0x0e,0x49,0x83,0xc1,0x08,0x4d,0x3b,0xca,0x75,0xeb,0xe9,0xdd,0,0,0,
                0x48,0x85,0xdb,0x0f,0x84,0xd4,0,0,0,0x48,0x89,0xbc,0x24,0x88,0,0,0,0x48,0x8d,0xbb,0x48,0x01,0,0,0x48,0x89,0xb4,0x24,0x80,0,0,0,
                0x48,0x89,0x54,0x24,0x48,0x89,0x6c,0x24,0x50,0x45,0x84,0xc0,0x74,0x6b,0x48,0x8b,0xcf,0xff,0x15,0x6f,0x29,0x54,0x01,
                0x48,0x8d,0x54,0x24,0x40,0x89,0x6c,0x24,0x40,0x48,0x8d,0x8b,0x38,0x01,0,0,0xe8,0x9a,0xab,0x11,0xff}}}},
        // Remove a name from the local player; the pinned bytes run to its jump into the locked remove 23c6ef0. Xbox:
        // both inlined (+148 lock, +138 map).
        {"backpack name remove",0x284a670,{0x40,0x53,0x48,0x83,0xec,0x20,0x8b,0xd9,0x33,0xd2,0x48,0x8b,0x0d,0xe7,0xce,0x37,0x05,0xe8,0x2a,0xba,0xb7,0xff,
                0x48,0x85,0xc0,0x74,0x0f,0x8b,0xd3,0x48,0x8b,0xc8,0x48,0x83,0xc4,0x20,0x5b,0xe9,0x56,0xc8,0xb7,0xff},
            {{"xbox",{0x48,0x83,0xec,0x38,0x48,0x8b,0x05,0x75,0xd3,0x00,0x02,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x28,0x48,0x8b,0x15,0x96,0x9c,0xbd,0x02,
                0x48,0x8b,0x42,0x40,0x48,0x63,0x52,0x38,0x4c,0x8d,0x04,0xd0,0x49,0x3b,0xc0,0x74,0x71,0x48,0x89,0x7c,0x24,0x30,0x48,0x8b,0x38,
                0x83,0xbf,0x88,0,0,0,0,0x74,0x0b,0x48,0x83,0xc0,0x08,0x49,0x3b,0xc0,0x75,0xeb,0xeb,0x50,0x89,0x4c,0x24,0x20,0x48,0x89,0x5c,0x24,0x48,
                0x48,0x8d,0x9f,0x48,0x01,0,0,0x48,0x8b,0xcb,0xff,0x15,0x50,0x28,0x54,0x01,0x48,0x8d,0x54,0x24,0x20,0x48,0x8d,0x8f,0x38,0x01,0,0,
                0xe8,0x7f,0xaa,0x11,0xff,0x83,0xf8,0xff,0x74,0x0e,0x8b,0xd0,0x48,0x8d,0x8f,0x38,0x01,0,0,0xe8,0xdc,0xc8,0x1d,0xff,
                0x48,0x85,0xdb,0x74,0x09,0x48,0x8b,0xcb,0xff,0x15,0x26,0x28,0x54,0x01}}}},
        // The player lookup (manager, index: +40 list, +38 count, player +88 index); the Xbox one loads the manager itself.
        {"backpack player lookup",0x23c60b0,{0x48,0x8b,0x41,0x40,0x48,0x63,0x49,0x38,0x4c,0x8d,0x04,0xc8,0x49,0x3b,0xc0,0x74,0x14,0x48,0x8b,0x08,0x39,0x91,0x88,0x00,0x00,0x00,0x74,0x0c,0x48,0x83,0xc0,0x08},
            {{"xbox",{0x48,0x8b,0x0d,0x69,0xef,0x06,0x03,0x48,0x8b,0x41,0x40,0x48,0x63,0x49,0x38,0x4c,0x8d,0x04,0xc8,0x49,0x3b,0xc0,0x74,0x1c,
                0x0f,0x1f,0x84,0,0,0,0,0,0x48,0x8b,0x08,0x39,0x91,0x88,0,0,0,0x74,0x0c,0x48,0x83,0xc0,0x08,0x49,0x3b,0xc0,0x75,0xec,0x33,0xc0,0xc3}}}},
        // Find a name on a player (player, &name): +148 lock, +138 map; the Xbox one calls the lock import directly.
        {"backpack name find",0x23c5d80,{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x30,0x48,0x8d,0x99,0x48,0x01,0x00,0x00,0x48,0x8b,0xf9,0x48,0x8b,0xcb,0x48,0x8b,0xf2,0xe8},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x30,0x48,0x8d,0x99,0x48,0x01,0,0,0x48,0x8b,0xf9,0x48,0x8b,0xcb,0x48,0x8b,0xf2,
                0xff,0x15,0xdb,0x83,0x9d,0x01,0x8b,0x06,0x48,0x8d,0x54,0x24,0x20,0x48,0x8d,0x8f,0x38,0x01,0,0,0x89,0x44,0x24,0x20,0xe8,0x04,0x06,0x5b,0xff}}}}};
    return calls;
}
bool backpackSignatures(const discovery::Sampler& s){return codepins::check(s,backpackCalls()).empty();}
void setLink(uint64_t* slot,uint64_t backpack,const std::function<void(uint64_t*)>& unlink,const std::function<void(uint64_t*)>& link){
    const uint64_t want=backpack?backpack+BackpackWeakTarget:0;
#ifndef MUTANT_GEAR_BACKPACK_LINK_SAME
    if(*slot==want)return;
#endif
#ifndef MUTANT_GEAR_BACKPACK_LINK_ORDER
    unlink(slot);*slot=want;
#else
    *slot=want;unlink(slot);
#endif
    link(slot);
}
bool BackpackRestore::copyAllowed(uint64_t source){
    uint64_t vt=0;q(s_,source,vt);
#ifndef MUTANT_GEAR_BACKPACK_SIGNATURE
    if(vt==s_.base+BackpackVtable&&!checked_){
        if(!warned_){warned_=true;if(log_)log_("GEAR backpack copies unavailable: restore signature check failed (count=1)\n");}
        return false;
    }
#endif
    return true;
}
bool BackpackRestore::owns(uint64_t e) const {
#ifdef MUTANT_GEAR_BACKPACK_OWN
    (void)e;return false;
#else
    return e&&(copies_.count(e)||recent_.count(e));
#endif
}
void BackpackRestore::note(unsigned kind){
    if(++restored_[kind]!=1||!log_)return;
    const char* names[]={"porter reference","inventory 0x0e183ae5","inventory 0x04b03cdc"};
    log_(std::string("GEAR backpack restored ")+names[kind]+" (count="+std::to_string(restored_[kind])+")\n");
}
void BackpackRestore::created(uint64_t e){if(e){copies_.insert(e);recent_.erase(e);restore();}}
void BackpackRestore::removed(uint64_t e){if(copies_.erase(e))recent_[e]=RemovalTicks;}
void BackpackRestore::tick(uint64_t porter){
#ifndef MUTANT_GEAR_BACKPACK_TORN
    if(!porter)return;   // a torn read is no new world: the copies still stand
#endif
    if(porter!=porter_){porter_=porter;copies_.clear();recent_.clear();}
    if(!checked_||!porter_)return;
    if(api_.alive)for(auto it=copies_.begin();it!=copies_.end();){
        uint64_t e=*it++;if(!api_.alive(e))removed(e);}
    restore();
    for(auto it=recent_.begin();it!=recent_.end();)if(!--it->second)it=recent_.erase(it);else ++it;
}
void BackpackRestore::restore(){
    if(!checked_||!porter_)return;
#ifndef MUTANT_GEAR_BACKPACK_WINDOW
    if(copies_.empty()&&recent_.empty())return;
#endif
    uint64_t real=0,e=0;
    if(!q(s_,porter_+FirstChild,e))return;
    for(unsigned n=0;e&&n<MaxNodes;++n){
        uint64_t vt=0,parent=0;
        if(!owns(e)&&q(s_,e,vt)&&vt==s_.base+BackpackVtable&&q(s_,e+ParentOffset,parent)&&parent==porter_){real=e;break;}
        if(!q(s_,e+NextSibling,e))break;
    }
#ifndef MUTANT_GEAR_BACKPACK_WORN
    if(!real)return;
#endif
    uint64_t ref=0;
    if(q(s_,porter_+PorterBackpack,ref)&&((ref>=BackpackWeakTarget&&owns(ref-BackpackWeakTarget))||(!ref&&!recent_.empty()))){
#ifndef MUTANT_GEAR_BACKPACK_SET
        api_.set(porter_,real);note(0);
#endif
    }
    for(unsigned i=0;i<2;++i){
        uint64_t child=0,parent=0;
        if(!q(s_,real+BackpackChildren[i],child)||!child||!q(s_,child+ParentOffset,parent)||parent!=real)continue;
        auto current=api_.find(BackpackNames[i]);if(!current)continue;
        if(*current&&(!q(s_,*current+ParentOffset,parent)||!owns(parent)))continue;
#ifndef MUTANT_GEAR_BACKPACK_NAMES
        // The native calls acquire/release Player+148 themselves; never hold it across either call. A duplicate is
        // ignored even with the register call's third argument false, so remove the proven copy's entry first.
        if(*current){
#ifndef MUTANT_GEAR_BACKPACK_DUPLICATE
            api_.erase(BackpackNames[i]);
#endif
        }
        api_.add(BackpackNames[i],child);note(i+1);
#endif
    }
}
Api nativeApi(discovery::Sampler& s,std::function<void(const std::string&)> log){
#ifndef _WIN32
    (void)s;(void)log;throw std::runtime_error("native gear API requires Windows");
#else
    static const codepins::Table entries={
        // Entity resource getter (entity+58), EntityResource_ExportedCreateEntity, Entity_ExportedSetVisible,
        // Entity_ExportedRemove (as puppet.cpp / double.cpp), and Entity_ExportedSetParentAndAttachToHelper's body.
        // Xbox: the getter's callee inlined, the creator's stack arguments read in another order (as puppet.cpp).
        {"entity resource getter",0x2362ba0,{0x48,0x85,0xc9,0x75,0x03,0x33,0xc0,0xc3,0x48,0x83,0xc1,0x58,0xe9,0xdf,0xbd,0xa7,0xff},
            {{"xbox",{0x40,0x53,0x48,0x83,0xec,0x20,0x33,0xdb,0x48,0x85,0xc9,0x74,0x32,0x48,0x8b,0x41,0x58}}}},
        {"create entity",0x23806a0,{0x48,0x83,0xec,0x58,0x48,0x8b,0x84,0x24,0x98,0,0,0,0x4c,0x8b,0x94,0x24,0x90,0,0,0,0x4c,0x8b,0x9c,0x24,0x88,0,0,0,0xc5,0xf8,0x10,0},
            {{"xbox",{0x48,0x83,0xec,0x58,0x48,0x8b,0x84,0x24,0x98,0,0,0,0x4c,0x8b,0x94,0x24,0x90,0,0,0,0xc5,0xf8,0x10,0,0x48,0x8d,0x44,0x24,0x40,0x48,0x89,0x44}}}},
        {"set visible",0x2361e90,{0x48,0x85,0xc9,0x0f,0x85,0xa7,0xd7,0xff,0xff,0xc3}},
        {"remove entity",0x2361c20,{0xe9,0x7b,0xae,0xfe,0xff}},
        {"set parent and attach",0x234ceb0,{0x48,0x85,0xc9,0x0f,0x84,0xd8,0,0,0,0x53,0x56,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,0x69,0x41,0xc1,0x02,0x48,0x33,0xc4,
                    0x48,0x89,0x44,0x24,0x48,0x48,0x8b,0xfa,0x48,0xc7,0x44,0x24,0x20,0,0,0,0,0x48,0x8b,0xd9,0x49,0x8b,0xd0,0x48,0x8d,0x4c,0x24,0x20,
                    0x41,0x0f,0xb6,0xf1,0xe8,0x11,0xdb,0x5b,0xff},
            // Xbox: the same (entity, parent, helper C string, flag); the name's length is counted inline before the string is made.
            {{"xbox",{0x48,0x85,0xc9,0x0f,0x84,0x21,0x01,0,0,0x53,0x55,0x56,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,0x09,0xf3,0x51,0x02,0x48,0x33,0xc4,
                    0x48,0x89,0x44,0x24,0x48,0x48,0x89,0xbc,0x24,0x88,0,0,0,0x49,0x8b,0xc0,0x48,0xc7,0xc7,0xff,0xff,0xff,0xff,
                    0x48,0xc7,0x44,0x24,0x20,0,0,0,0,0x4c,0x8b,0xc7,0x41,0x0f,0xb6,0xd9,0x48,0x8b,0xea,0x48,0x8b,0xf1}}}},
        // AttachToEntityMover_ExportedSetLocalMatrix (the copy's plain helper mover keeps its matrix at mover+0x60, flag +0xa0).
        {"set local matrix",SetLocalMatrixCall,{0x48,0x83,0xec,0x18,0x48,0x85,0xc9,0x74,0x7e,0xc5,0xf8,0x10,0x02,0xc5,0xfa,0x7f,0x41,0x60,0xc5,0xf8,0x10,0x4a,0x10,0xc5,0xfa,0x7f,0x49,0x70,0xc5,0xf8,0x10,0x42},
            // Xbox: the same rows stored at +60..+9f (unaligned stores, no frame), the identity flag at +a0.
            {{"xbox",{0x48,0x85,0xc9,0x0f,0x84,0x85,0,0,0,0xc5,0xf8,0x10,0x02,0xc5,0xf8,0x11,0x41,0x60,0xc5,0xf8,0x10,0x42,0x10,0xc5,0xf8,0x11,0x41,0x70,0xc5,0xf8,0x10,0x42}}}}};
    static codepins::Once checkedPins;checkedPins.require(s,entries,"gear functions");   // once per image (codepins.h), not a scan of the code
    using AttachFn=void(*)(uint64_t,uint64_t,const char*,bool);using VisibleFn=void(*)(uint64_t,bool);
    auto get=reinterpret_cast<puppet::GetResourceFn>(s.base+entries[0].rva);auto create=reinterpret_cast<puppet::CreateFn>(s.base+entries[1].rva);
    auto visible=reinterpret_cast<VisibleFn>(s.base+entries[2].rva);auto remove=reinterpret_cast<puppet::RemoveFn>(s.base+entries[3].rva);
    auto attach=reinterpret_cast<AttachFn>(s.base+entries[4].rva);
    using LocalFn=void(*)(uint64_t,const float*);auto setLocal=reinterpret_cast<LocalFn>(s.base+entries[5].rva);
    // Identity of each made piece: its vtable and resource reference when made.
    struct Made{uint64_t vtable=0,resourceRef=0;};auto made=std::make_shared<std::map<uint64_t,Made>>();
    auto* sp=&s;auto carriers=std::make_shared<std::vector<std::unique_ptr<EmptyCarrier>>>();   // kept for the process
    auto identity=[sp,made](uint64_t e){auto it=made->find(e);uint64_t v=0,r=0;
        return it!=made->end()&&q(*sp,e,v)&&v==it->second.vtable&&q(*sp,e+0x58,r)&&r==it->second.resourceRef;};
    const bool checked=backpackSignatures(s);
    BackpackApi ba;
    if(checked){
        using Link=void(*)(uint64_t*);
        using Find=uint64_t(*)(uint64_t,const uint32_t*);using Add=void(*)(uint32_t,uint64_t,bool);using Erase=void(*)(uint32_t);
        const auto& calls=backpackCalls();
        auto find=reinterpret_cast<Find>(s.base+calls[BackpackFind].rva);
        auto add=reinterpret_cast<Add>(s.base+calls[BackpackAdd].rva);auto erase=reinterpret_cast<Erase>(s.base+calls[BackpackErase].rva);
        auto unlink=reinterpret_cast<Link>(s.base+calls[BackpackUnlink].rva),link=reinterpret_cast<Link>(s.base+calls[BackpackLink].rva);
        ba.set=[unlink,link](uint64_t porter,uint64_t real){setLink(reinterpret_cast<uint64_t*>(porter+PorterBackpack),real,unlink,link);};
        // The local porter's Player as the game's own lookup 0x23c60b0(manager, 0) finds it (localplayer.h), read.
        ba.find=[sp,find](uint32_t name)->std::optional<uint64_t>{
            const uint64_t p=localplayer::resolve(*sp).record;if(!p)return std::nullopt;return find(p,&name);};
        ba.add=[add](uint32_t name,uint64_t child){add(name,child,false);};
        ba.erase=erase;ba.alive=identity;
    }
    auto backpack=std::make_shared<BackpackRestore>(s,std::move(ba),checked,std::move(log));
    Api a;
    a.restoreBackpack=[backpack](uint64_t porter){backpack->tick(porter);};
    a.resource=[get,backpack](uint64_t e){return backpack->copyAllowed(e)?get(e):uint64_t(0);};
    a.create=[sp,made,create,remove,carriers,backpack](uint64_t resource,const puppet::Transform& t){
        uint64_t vt=0;require(q(*sp,resource,vt)&&sp->region(vt,8,true),"gear resource vtable outside image");
        uint64_t e=puppet::invokeCreate(create,resource,t);
        // A backpack copy needs a carrier before its first update (gear.h, EmptyCarrier).
        uint64_t ev=0;
        if(e&&q(*sp,e,ev)&&ev==sp->base+BackpackVtable){
            // MsgEntityInit has already run and may have replaced the porter's reference. Record this copy before
            // searching the porter's children (the initializer temporarily parents the copy there too).
            backpack->created(e);
            uint64_t component=carrierComponent(*sp,e),current=1;
            if(component&&q(*sp,component+ComponentCarrier,current)&&!current){
                carriers->push_back(std::make_unique<EmptyCarrier>());
                *reinterpret_cast<uint64_t*>(component+ComponentCarrier)=carriers->back()->address();
            } else if(!component){
                // A backpack without the component the update needs: removed at once rather than left to fault.
                backpack->removed(e);puppet::invokeRemove(remove,e);return uint64_t(0);
            }
        }
        if(e){Made m;require(q(*sp,e,m.vtable)&&sp->region(m.vtable,8,true),"gear piece vtable outside image");q(*sp,e+0x58,m.resourceRef);(*made)[e]=m;}
        return e;};
    a.attach=[identity,attach](uint64_t e,uint64_t parent,const std::string& helper){require(identity(e),"gear piece identity changed");attach(e,parent,helper.c_str(),false);};
    a.visible=[identity,visible](uint64_t e,bool on){if(identity(e))visible(e,on);};
    // Only a made piece whose mover is the plain helper mover the attach call installed.
    a.localMatrix=[identity,setLocal,sp](uint64_t e,const Mat44& m){
        uint64_t mover=0,v=0;
        if(!identity(e)||!q(*sp,e+Mover,mover)||!mover||!q(*sp,mover,v)||v!=sp->base+HelperMoverVtable)return;
        const Mat44 g=samLocal(m);setLocal(mover,g.data());};
    a.rawLocal=[identity,setLocal,sp](uint64_t e,const Mat44& m){
        uint64_t mover=0,v=0;
        if(!identity(e)||!q(*sp,e+Mover,mover)||!mover||!q(*sp,mover,v)||v!=sp->base+HelperMoverVtable)return;
        for(float x:m)if(!std::isfinite(x))return;
        setLocal(mover,m.data());};
    a.remove=[identity,made,remove,backpack](uint64_t e){if(identity(e)){backpack->removed(e);puppet::invokeRemove(remove,e);made->erase(e);}};
    a.alive=identity;
    a.sourceValid=[sp](uint64_t source,uint64_t porter){return sourceWorn(*sp,porter,source);};
    a.sourceState=[sp](uint64_t source,uint64_t porter)->std::optional<std::pair<bool,bool>>{
        uint64_t vtable=0,parent=0,flags=0;
        if(!porter||!q(*sp,source,vtable)||!q(*sp,source+ParentOffset,parent)||!parent||!q(*sp,source+Flags,flags))return std::nullopt;
        if(vtable!=sp->base+EntityVtable&&vtable!=sp->base+BackpackVtable&&vtable!=sp->base+WeaponVtable)return std::nullopt;
        return std::make_pair((flags&FlagVisible)!=0,parent==porter);};
    a.sourceShow=[state=a.sourceState,visible](uint64_t source,uint64_t porter,bool on){if(state(source,porter))visible(source,on);};   // a gear entity of this build (the cargo menu's double holds it too)
    return a;
#endif
}
std::vector<std::string> describeBody(const discovery::Sampler& s,uint64_t body,mod::ImageBase image,
    const std::function<std::optional<std::array<double,3>>(uint64_t)>& position){
    std::vector<std::string> rows;auto nodes=snapshot(s,body);std::map<std::string,std::array<double,3>> first;
    auto hex=[](uint64_t v){char b[24];std::snprintf(b,sizeof b,"%llx",(unsigned long long)v);return std::string(b);};
    auto cls=[&](uint64_t vt){return vt==image+EntityVtable?std::string("Entity"):vt==image+BackpackVtable?std::string("Backpack"):vt==image+WeaponVtable?std::string("Weapon"):"vt "+hex(vt>=image?vt-image:vt);};
    auto mover=[&](uint64_t vt){return vt==0?std::string("none"):vt==image+HelperMoverVtable?std::string("plain"):vt==image+BackpackMoverVtable?std::string("customized"):"vt "+hex(vt>=image?vt-image:vt);};
    for(size_t i=0;i<nodes.size();++i){
        auto& n=nodes[i];std::string row="GEARBODY "+std::to_string(i)+" entity "+hex(n.entity)+" class "+cls(n.vtable)+" parent "+(n.parent<0?std::string("body"):std::to_string(n.parent))
            +" helper "+(n.helper.empty()?std::string("-"):n.helper)+" mover "+mover(n.moverVtable)+" visible "+((n.flags&FlagVisible)?"1":"0");
        if(auto p=position?position(n.entity):std::nullopt){
            char b[96];std::snprintf(b,sizeof b," at %.2f,%.2f,%.2f",(*p)[0],(*p)[1],(*p)[2]);row+=b;
            if(!n.helper.empty()){auto it=first.find(n.helper);
                if(it==first.end())first[n.helper]=*p;
                else{std::snprintf(b,sizeof b," offset from the first on this helper %.2f,%.2f,%.2f",(*p)[0]-it->second[0],(*p)[1]-it->second[1],(*p)[2]-it->second[2]);row+=b;}}
        }
        rows.push_back(row);
    }
    if(rows.empty())rows.push_back("GEARBODY nothing under that body");
    return rows;
}
}
