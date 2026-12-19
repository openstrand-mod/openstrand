#include "looks.h"
#include "gear.h"
#include "codepins.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <stdexcept>
static_assert(mod::looks::WireType==mod::gear::GearWireType,"looks ride in the gear state");
namespace mod::looks {
namespace {
bool q(const discovery::Sampler& s,uint64_t a,uint64_t& v){v=0;return a&&a<0x800000000000ULL&&s.read(a,&v,8);}
bool valid(const Looks& l){
    if(l.suit!=None&&l.suit>SuitGold)return false;
    if(l.exos!=None&&l.exos>=ExosCount)return false;
    if(l.skeleton>=SkeletonTypes||l.hoodType>=HoodTypes)return false;
    return true;
}
std::string hex(uint64_t v){char b[24];std::snprintf(b,sizeof b,"0x%llx",static_cast<unsigned long long>(v));return b;}
}
uint8_t usableExos(const Looks& l){
#ifndef MUTANT_LOOKS_PORTER_ONLY
    return l.porterSuit&&l.exos<ExosCount?l.exos:None;
#else
    return l.exos<ExosCount?l.exos:None;   // an index from another suit's list is taken as the porter suit's
#endif
}
uint64_t inventoryOf(const discovery::Sampler& s,uint64_t porter){
    uint64_t v=0,inv=0,owner=0;
    if(!q(s,porter,v)||v!=s.base+PorterVtable)return 0;
    if(!q(s,porter+PorterInventory,inv)||!inv||!q(s,inv,v)||v!=s.base+InventoryVtable||!q(s,inv+ComponentOwner,owner)||owner!=porter)return 0;
    return inv;
}
std::optional<Looks> read(const discovery::Sampler& s,uint64_t porter){
    uint64_t v=0,inv=0,sc=0,owner=0;
    if(!q(s,porter,v)||v!=s.base+PorterVtable)return std::nullopt;
    if(!q(s,porter+PorterInventory,inv)||!inv||!q(s,inv,v)||v!=s.base+InventoryVtable||!q(s,inv+ComponentOwner,owner)||owner!=porter)return std::nullopt;
    if(!q(s,porter+PorterStreaming,sc)||!sc||!q(s,sc,v)||v!=s.base+StreamingVtable||!q(s,sc+ComponentOwner,owner)||owner!=porter)return std::nullopt;
    uint8_t b[6]{},variant=0,exos=None;
    if(!s.read(inv+InventoryOutfit,b,sizeof b)||!s.read(sc+StreamingVariant,&variant,1)||!s.read(porter+PorterExos,&exos,1))return std::nullopt;
    Looks l;
    l.lens[0]=b[0];l.lens[1]=b[1];l.frame[0]=b[2];l.frame[1]=b[3];l.cap=b[4];l.suit=b[5];
    l.porterSuit=variant==PorterSuitVariant;
    // The exos index is the porter suit's own list: sent only while he wears that suit (game_offsets.md).
    l.exos=l.porterSuit&&exos<ExosCount?exos:None;
    if(l.suit!=None&&l.suit>SuitGold)l.suit=None;
    return l;
}
ds::CargoEvent encode(const Looks& l){
    ds::CargoEvent e;e.type=WireType;
    const uint32_t flags=(l.porterSuit?1u:0u)|uint32_t(l.skeleton&7)<<1|(l.hood?1u:0u)<<4|uint32_t(l.hoodType&3)<<5;
    e.item=uint32_t(l.suit)|uint32_t(l.cap)<<8|uint32_t(l.exos)<<16|flags<<24;
    e.ref=WireMark|uint64_t(l.lens[0])|uint64_t(l.lens[1])<<8|uint64_t(l.frame[0])<<16|uint64_t(l.frame[1])<<24;
    return e;
}
bool isLooks(const ds::CargoEvent& e){return e.type==WireType&&(e.ref>>32)==1;}
std::optional<Looks> decode(const ds::CargoEvent& e){
    if(!isLooks(e))return std::nullopt;
    Looks l;
    l.suit=uint8_t(e.item);l.cap=uint8_t(e.item>>8);l.exos=uint8_t(e.item>>16);
    uint8_t flags=uint8_t(e.item>>24);
#ifndef MUTANT_LOOKS_FLAGS
    if(flags&0x80u)return std::nullopt;
#endif
    l.porterSuit=flags&1;l.skeleton=uint8_t(flags>>1&7);l.hood=(flags>>4&1)!=0;l.hoodType=uint8_t(flags>>5&3);
    l.lens[0]=uint8_t(e.ref);l.lens[1]=uint8_t(e.ref>>8);l.frame[0]=uint8_t(e.ref>>16);l.frame[1]=uint8_t(e.ref>>24);
#ifndef MUTANT_LOOKS_RANGE
    if(!valid(l))return std::nullopt;
#endif
    return l;
}
bool Sender::due(const std::optional<Looks>& read,uint64_t now,bool resend){
    if(!read)return false;
    if(!candidate_||*read!=*candidate_){candidate_=read;since_=now;}
#ifndef MUTANT_LOOKS_STABLE
    if(now-since_<Stable)return false;
#endif
    bool changed=!sent_||*candidate_!=*sent_;
    if(!resend&&!changed)return false;
    sent_=candidate_;return true;
}
void Dress::step(uint64_t body,const Looks& want,const std::function<Heads()>& findHeads,Api& api,uint64_t now,const std::function<void(const std::string&)>& log){
    if(!body)return;
    if(body!=body_){*this=Dress{};body_=body;}   // a new body wears nothing yet (nor does it keep the old one's variation)
    if(now<next_)return;
    next_=now+StepMs;
    if(api.valid&&!api.valid(body))return;
    auto say=[&](const std::string& row){if(log)log(row);};
    // 1. The exos variation (silver and gold suits, glove and exoskeleton tints). A change of the wanted index holds for
    // SettleMs before the body changes (a sender's first frames read 0xff); the first index the body is given needs no wait.
    const uint8_t wantExos=usableExos(want);
    if(wantExos!=pending_){
        bool first=pending_==0xfe&&!resource_&&wantExos!=None;
        pending_=wantExos;pendingAt_=first&&now>=SettleMs?now-SettleMs:now;
    }
#ifndef MUTANT_LOOKS_SETTLE
    const bool due=wantExos!=exos_&&now>=pendingAt_&&now-pendingAt_>=SettleMs;
#else
    const bool due=wantExos!=exos_;
#endif
    if(due&&(resource_||wantExos==None||now>=retryAt_)){
        if(resource_){
            bool gone=api.removeExos&&api.removeExos(body,resource_);
            say("LOOKS exos variation "+std::to_string(exos_)+" removed"+(gone?"":" (component already gone)")+"\n");
            resource_=0;exos_=None;
#ifndef MUTANT_LOOKS_COLOUR_FORGET
            colour_=None;   // a variation change rebuilds the materials: the colour is set again
#endif
            ++n_.removes;return;
        }
        if(wantExos==None){exos_=None;return;}
        uint64_t r=api.addExos?api.addExos(body,wantExos):0;
        if(!r){failed_=wantExos;retryAt_=now+RetryMs;++n_.refused;say("LOOKS exos variation "+std::to_string(wantExos)+" refused (this game cannot give it); the colour goes on\n");}
        else{
            resource_=r;exos_=wantExos;
#ifndef MUTANT_LOOKS_COLOUR_FORGET
            colour_=None;
#endif
            ++n_.adds;say("LOOKS exos variation "+std::to_string(wantExos)+" added (resource "+hex(r)+")\n");return;
        }
    }
    // 2. The suit colour 0..14. Silver and gold (15, 16) leave the variable as it is, as the game does for the porter.
#ifndef MUTANT_LOOKS_COLOUR_LIMIT
    if(want.suit<SuitColours&&colour_!=want.suit){
#else
    if(want.suit<=SuitGold&&colour_!=want.suit){
#endif
        if(api.colour&&api.colour(body,want.suit)){colour_=want.suit;++n_.colours;say("LOOKS suit colour "+std::to_string(want.suit)+" set\n");}
        else ++n_.refused;
        return;
    }
    // 3. The head items (the copies of the cap and the glasses): once per copy and value.
    if(!findHeads||(want.cap==None&&want.lens[0]==None&&want.lens[1]==None))return;
    const Heads heads=findHeads();
    if(heads.cap&&want.cap!=None&&api.cap&&(cap_!=want.cap||capFor_!=heads.cap)){
        if(api.cap(heads.cap,want.cap)){cap_=want.cap;capFor_=heads.cap;++n_.caps;say("LOOKS cap colour "+std::to_string(want.cap)+" set\n");}
        else ++n_.refused;
        return;
    }
    for(unsigned side=0;side<2;++side){
        uint32_t key=uint32_t(want.lens[side])|uint32_t(want.frame[side])<<8;
        if(!heads.glasses[side]||want.lens[side]==None||want.frame[side]==None||!api.glasses)continue;
        if(glasses_[side]==key&&glassesFor_[side]==heads.glasses[side])continue;
        if(api.glasses(heads.glasses[side],side,want.lens[side],want.frame[side])){glasses_[side]=key;glassesFor_[side]=heads.glasses[side];++n_.glasses;
            say("LOOKS glasses "+std::string(side?"B":"A")+" lens "+std::to_string(want.lens[side])+" frame "+std::to_string(want.frame[side])+" set\n");}
        else ++n_.refused;
        return;
    }
}
void Dressers::tick(const std::vector<Wearer>& wearers,Api& api,uint64_t now,const std::function<void(const std::string&)>& log){
#ifndef MUTANT_LOOKS_FORGET
    for(auto it=dresses_.begin();it!=dresses_.end();){
        bool listed=std::any_of(wearers.begin(),wearers.end(),[&](const Wearer& w){return w.key==it->first&&w.body;});
        if(listed)++it;else it=dresses_.erase(it);}
#endif
    for(auto& w:wearers){
        if(!w.body||!w.looks)continue;   // nothing arrived from that player (or no body yet): nothing is guessed
        auto key=w.key;
        dresses_[key].step(w.body,*w.looks,w.heads,api,now,[&](const std::string& row){if(log)log("LOOKS player "+std::to_string(key)+row.substr(row.rfind("LOOKS",0)==0?5:0));});
    }
}
uint32_t crc32c(const uint8_t* bytes,size_t size,uint32_t acc){
    static const auto table=[]{std::array<uint32_t,256> t{};for(uint32_t i=0;i<256;++i){uint32_t v=i;for(int k=0;k<8;++k)v=v&1?(v>>1)^0x82F63B78u:v>>1;t[i]=v;}return t;}();
    for(size_t i=0;i<size;++i)acc=table[(acc^bytes[i])&0xff]^(acc>>8);
    return acc;
}
uint32_t nameHash(const discovery::Sampler& s,uint64_t text){
    uint32_t cached=0;
    if(!text||!s.read(text-TextLength,&cached,4))return 0;
#ifndef MUTANT_LOOKS_HASH_CACHE
    if(cached!=0xffffffffu)return cached;
    uint32_t length=0;uint8_t bytes[256];
    if(!s.read(text-8,&length,4)||length>sizeof bytes||(length&&!s.read(text,bytes,length)))return 0;
    return crc32c(bytes,length,0)&0x7fffffffu;
#else
    return cached;
#endif
}
Heads headsOf(const discovery::Sampler& s,uint64_t body,const Tags& tags){
    Heads out;uint64_t child=0;
    if(!q(s,body+gear::FirstChild,child))return out;
    for(unsigned n=0;child&&n<gear::MaxSiblings;++n){
        uint32_t count=0;uint64_t array=0;
        if(s.read(child+gear::ComponentCount,&count,4)&&q(s,child+gear::ComponentArray,array)&&array)
            for(uint32_t i=0;i<count&&i<gear::MaxComponents;++i){
                uint64_t comp=0,res=0,text=0;
                if(!q(s,array+8*i,comp)||!comp||!q(s,comp+ComponentResource,res)||!res||!q(s,res+ResourceText,text)||!text)continue;
                uint32_t hash=nameHash(s,text);
                if(!hash)continue;
                if(hash==tags.cap&&!out.cap)out.cap=child;
                for(unsigned side=0;side<2;++side)if(hash==tags.glasses[side]&&!out.glasses[side])out.glasses[side]=child;
            }
        if(!q(s,child+gear::NextSibling,child))break;
    }
    return out;
}
Api nativeApi(discovery::Sampler& s,std::function<uint64_t()> porter,std::function<bool(uint64_t)> ours){
#ifndef _WIN32
    (void)s;(void)porter;(void)ours;throw std::runtime_error("native looks API requires Windows");
#else
    // The Xbox build has the same functions with its own bytes: a stack cookie in the colour setters and the glasses, the
    // suit colour limit as an immediate (cmp sil,0xf) instead of the byte at SuitLimitRva, the entity's remove with more
    // stack, and the variation lookup with the resource getter inlined (same arguments: component, index).
    static const codepins::Table entries={
        {"suit colour",SuitColourCall,{0x40,0x56,0x48,0x83,0xec,0x40,0x3a,0x15,-1,-1,-1,-1,0x0f,0xb6,0xf2,0x0f,0x83},
            {{"xbox",{0x40,0x56,0x48,0x83,0xec,0x70,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x50,0x0f,0xb6,0xf2,0x40,0x80,0xfe,0x0f,0x0f,0x83}}}},
        {"cap colour",CapColourCall,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0xb9,0x80,0x01,0x00,0x00},
            {{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x6c,0x24,0x20,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x70,0xc5,0xf8,0x29,0x74,0x24,0x60,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4}}}},
        {"glasses",GlassesCall,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x55,0x57,0x41,0x54,0x41,0x56,0x41,0x57,0x48,0x8b,0xec,0x48,0x83,0xec,0x60,0x48,0x8b,0x99,0x80,0x01,0x00,0x00},
            {{"xbox",{0x40,0x55,0x53,0x56,0x57,0x41,0x54,0x41,0x55,0x48,0x8d,0x6c,0x24,0xd1,0x48,0x81,0xec,0x88,0x00,0x00,0x00,0xc5,0xf8,0x29,0x74,0x24,0x70,0x48,0x8b,0x05,-1,-1}}}},
        {"apply variation",ApplyVariationCall,{0x48,0x83,0xec,0x28,0x48,0x85,0xc9,0x74,0x19,0x48,0x85,0xd2,0x74,0x14,0x41,0xb0,0x01,0xe8}},
        {"remove component",RemoveComponentCall,{0x4c,0x8b,0xdc,0x56,0x57,0x48,0x83,0xec,0x78,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x58,0x48,0x8b,0x81,0x88,0x00,0x00,0x00},
            {{"xbox",{0x4c,0x8b,0xdc,0x53,0x57,0x48,0x81,0xec,0x98,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x68,0x48,0x8b,0x81,0x88}}}},
        {"variation of",VariationOfCall,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x79,0x78,0x48,0x63,0xda},
            {{"xbox",{0x40,0x53,0x55,0x41,0x56,0x48,0x83,0xec,0x20,0x48,0x8b,0x41,0x78,0x33,0xed,0x48,0x8b,0xd9,0x4c,0x63,0xf2}}}}};
    static codepins::Once checked;checked.require(s,entries,"looks functions");
    // The limit the colour function compares with, and the shader variable's name hash (checked once: a different build
    // would colour the wrong thing).
    uint8_t limit=0;uint32_t hash=0;
    if(!s.read(s.base+SuitLimitRva,&limit,1)||limit!=SuitColours||!s.read(s.base+SuitHashRva,&hash,4)||hash!=0x2967e719u)throw std::runtime_error("looks: the suit colour constants differ");
    using ColourFn=void(*)(uint64_t,uint8_t);using CapFn=void(*)(uint64_t,uint8_t);using GlassesFn=void(*)(uint64_t,int,char,uint8_t);
    using ApplyFn=void(*)(uint64_t,uint64_t);using RemoveFn=void(*)(uint64_t,uint64_t);using VariationFn=uint64_t(*)(uint64_t,int);
    auto colour=reinterpret_cast<ColourFn>(s.base+SuitColourCall);auto cap=reinterpret_cast<CapFn>(s.base+CapColourCall);
    auto glasses=reinterpret_cast<GlassesFn>(s.base+GlassesCall);auto apply=reinterpret_cast<ApplyFn>(s.base+ApplyVariationCall);
    auto remove=reinterpret_cast<RemoveFn>(s.base+RemoveComponentCall);auto variationOf=reinterpret_cast<VariationFn>(s.base+VariationOfCall);
    auto* sp=&s;
    // A body of ours: the body is the double's class, and its art parts data (+180) is its own (0x284cda0 reads +180 and +f0).
    auto body=[sp,ours](uint64_t e){uint64_t v=0,art=0;return q(*sp,e,v)&&(v==sp->base+game::DSPlayerAKukanEntity::Vtable||(ours&&ours(e)))&&q(*sp,e+EntityArt,art)&&art;};
    // A body's variation components: component +30 is an ArtPartsVariationResource, +48 the body.
    auto find=[sp](uint64_t e,uint64_t resource)->uint64_t{
        uint32_t n=0;uint64_t array=0;
        if(!sp->read(e+gear::ComponentCount,&n,4)||!q(*sp,e+gear::ComponentArray,array)||!array||n>512)return 0;
        for(uint32_t i=0;i<n;++i){uint64_t c=0,r=0,owner=0;if(q(*sp,array+8*i,c)&&c&&q(*sp,c+ComponentOwner,owner)&&owner==e&&q(*sp,c+ComponentResource,r)&&r==resource)return c;}
        return 0;};
    Api a;
    a.valid=[body](uint64_t e){return body(e);};
    a.colour=[colour,body](uint64_t e,uint8_t c){if(!body(e)||c>=SuitColours)return false;colour(e,c);return true;};
    a.addExos=[sp,porter,variationOf,apply,body](uint64_t e,uint8_t index)->uint64_t{
        // The resource is THIS porter's own porter-suit variation: refused unless he wears that suit (the same list).
        uint64_t p=porter?porter():0,sc=0,v=0;uint8_t variant=1;
        if(!body(e)||!p||!q(*sp,p+PorterStreaming,sc)||!sc||!q(*sp,sc,v)||v!=sp->base+StreamingVtable||!sp->read(sc+StreamingVariant,&variant,1)||variant!=PorterSuitVariant||index>=ExosCount)return 0;
        uint64_t r=variationOf(sc,index);
        if(!r)return 0;
        apply(e,r);return r;};
    a.removeExos=[body,find,remove](uint64_t e,uint64_t resource){if(!body(e))return false;uint64_t c=find(e,resource);if(!c)return false;remove(e,c);return true;};
    a.cap=[cap,sp](uint64_t e,uint8_t c){uint64_t art=0;if(!q(*sp,e+EntityArt,art)||!art)return false;cap(e,c);return true;};
    a.glasses=[glasses,sp](uint64_t e,unsigned side,uint8_t lens,uint8_t frame){uint64_t art=0;if(side>1||!q(*sp,e+EntityArt,art)||!art)return false;glasses(e,int(side),char(lens),frame);return true;};
    return a;
#endif
}
}
