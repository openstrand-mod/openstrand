#include "ui_native.h"
#include "codepins.h"
#include "image.h"
#include "codepatch.h"
#include "localplayer.h"
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::uinative {
namespace {
std::string hex(uint64_t v){char b[24];std::snprintf(b,sizeof b,"0x%llx",static_cast<unsigned long long>(v));return b;}
bool pointerLike(uint64_t v){return v>=0x10000&&v<0x800000000000ULL;}
template<class T> std::optional<T> rd(const discovery::Sampler& s,uint64_t a){T v{};if(!a||!s.read(a,&v,sizeof v))return std::nullopt;return v;}
std::optional<uint64_t> ptrAt(const discovery::Sampler& s,uint64_t a){const auto v=rd<uint64_t>(s,a);if(!v||!pointerLike(*v))return std::nullopt;return v;}
}
const std::vector<Pin>& playerPins(){
    static const std::vector<Pin> p={
        {"string from UTF-16",MakeStringRva,{0x40,0x53,0x48,0x83,0xec,0x20,0x45,0x33,0xc0,0x48,0x8b,0xd9,0x4c,0x89,0x01,0x66},{{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57}}}},
        {"string release",ReleaseRva,{0x48,0x8b,0x09,0xb8,0xff,0xff,0xff,0xff,0xf0,0x0f,0xc1,0x01,0x83,0xf8,0x01,0x0f}},
        {"HUD text set",SetTextRva,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48}},
        // The HUD canvas.
        {"the info log's pre-update (ret)",PreUpdateOriginal,{0xc2,0x00,0x00}},
        {"HUDTextResource constructor",TextResCtorRva,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,-1,-1,-1,-1},{{"xbox",{0x48,0x83,0xec,0x28,0xe8,-1,-1,-1,-1,0x4c,0x8d,0x05,-1,-1,-1,-1,0x33,0xd2}}}},
        {"String copy",StringCopyRva,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48}},
        {"HUD element factory",FactoryRva,{0x40,0x55,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x58,0x48,0x8b,0x01,0x48,0x8b,0xea},{{"xbox",{0x40,0x53,0x55,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x50,0x48,0x8b,0x01,0x49,0x8b,0xf0}}}},
        {"HUD draw root add",AddRootRva,{0x48,0x63,0xc2,0x48,0x81,0xc1,0x58,0x1e,0x00,0x00,0x48,0xc1,0xe0,0x04,0x49,0x8b},{{"xbox",{}}}},
        {"HUD draw root remove",RemoveRootRva,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x63,0xda,0x49,0x8b,0xd0,0x48,0xc1,0xe3,0x04},{{"xbox",{}}}},
        {"HUD element show",ShowElementRva,{0x48,0x8b,0xc4,0x53,0x55,0x48,0x83,0xec,0x58,0x0f,0xb6,0xea,0xc5,0xf8,0x29,0x78},{{"xbox",{0x40,0x53,0x48,0x83,0xec,0x50,0x0f,0xb6,0xda,0xc5,0xf8,0x29,0x7c,0x24,0x30,0xc5,0xf8,0x28,0xfa}}}},
        // The layer our text goes in: a HUDLayerResource constructor taking the object in rdx (Xbox: r8 holds it, one base call).
        {"HUD layer resource constructor",LayerResCtorRva,{0x48,0x85,0xd2,0x74,0x29,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xca,0x48,0x8b,0xda},
            {{"xbox",{0x48,0x83,0xec,0x28,0x4c,0x8b,0xc2,0x48,0x85,0xd2,0x74,0x1d,0x48,0x8b,0xca,0xe8,-1,-1,-1,-1}}}},
        // Menus and input locks.
        {"open menu page",OpenPageRva,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,0x55}},
        {"menu resource",MenuResourceRva,{0x40,0x56,0x48,0x83,0xec,0x20,0x48,0x8b,0x81,0x88,0x03,0x00,0x00,0x48,0x8b,0xf1},{{"xbox",{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x83,0xb9,0x88,0x03,0x00,0x00,0x00,0x48,0x8b,0xf9}}}},
        {"dialogue record copy",CopyRecordRva,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x48,0x89,0x7c,0x24,0x18,0x4c},{{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x8b,0x02}}}},
        {"fact context",FactContextRva,{0x48,0x8d,0x05,-1,-1,-1,-1,0xc3},{{"xbox",{}}}},
        {"fact set",SetFactRva,{0x48,0x85,0xc9,0x0f,0x84,0x67,0x01,0x00,0x00,0x55,0x57,0x48,0x83,0xec,0x68,0x48},{{"xbox",{}}}},
        {"UI busy test",BusyRva,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x84,0xd2,0x75,0x66,0x48,0x8b,0x91},{{"xbox",{0x4c,0x8b,0xc1,0x84,0xd2,0x0f,0x85,-1,-1,-1,-1,0x48,0x8b,0x91,0x50,0x01,0x00,0x00}}}},
        {"dialogue record fill",FillRecordRva,{0x40,0x53,0x48,0x83,0xec,0x20,0x41,0x0f,0xb6,0xc0,0x48,0x8b,0xda,0x44,0x88,0x42},{{"xbox",{0x48,0x89,0x4c,0x24,0x08,0x53,0x48,0x83,0xec,0x30,0x41,0x0f,0xb6,0xc0,0x48,0x8b,0xda}}}},
        {"empty string",EmptyStringRva,{0xb8,0x01,0x00,0x00,0x00,0xf0,0x0f,0xc1,0x05,-1,-1,-1,-1,0x48,0x8d,0x15},{{"xbox",{}}}},
        {"string assign",AssignRva,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x8b,0xfa}},
        {"string assign from chars",AssignCharsRva,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x49,0xc7,0xc0,0xff,0xff,0xff,0xff}},
        {"quit menu",QuitMenuRva,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x30,0x48,0x8b,0xf9,0x48,0x8d,0x0d},{{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x30,0x44,0x0f,0xb6,0x15,-1,-1,-1,-1}}}},
        {"focused index",FocusedRva,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48}},
        {"data tree child",ChildRva,{0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x49},{{"xbox",{0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,0x41,0x56,0x48,0x83,0xec,0x20}}}},
        {"OnDecide thunk",DecideThunk,{0xe9,0xab,0x59,0x01,0x00}},
        {"dialogue DataSource fill",DsFillRva,{0x4c,0x8b,0xdc,0x55,0x41,0x54,0x49,0x8d,0x6b,0xa1,0x48,0x81,0xec,0xb8,0x00,0x00},{{"xbox",{0x4c,0x8b,0xdc,0x55,0x41,0x55,0x49,0x8d,0x6b,0xa1,0x48,0x81,0xec,0xb8,0x00,0x00,0x00}}}},
        {"input lock (all)",LockAllRva,{0x40,0x55,0x48,0x8d,0x6c,0x24,0xa9,0x48,0x81,0xec,0xb0,0x00,0x00,0x00,0x48,0x8b}},
        {"input unlock",UnlockRva,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48},{{"xbox",{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x99,0xf8,0x7f,0x00,0x00}}}}};
    return p;}
std::string checkPinList(const discovery::Sampler& s,mod::ImageBase base,const std::vector<Pin>& list){
    (void)base;   // the sampler's own image: on a mapped build a moved rel32 (the OnDecide thunk's) is the same code (codepins.h)
    for(const auto& p:list){
        // Code the running build has no function for by design ({"xbox",{}}): its callers there do the work another way.
#ifndef MUTANT_UINATIVE_ABSENT_CHECKED
        bool own=false;if(codepins::wanted(s,p,own).empty()&&own)continue;
#endif
#ifndef MUTANT_UINATIVE_PIN_BYTES
        if(auto why=codepins::differs(s,p);!why.empty())
            return why.find("not readable")!=std::string::npos?std::string(p.name)+" is not readable"
                  :why.find("no place")!=std::string::npos?why
                  :why.find("this build's own bytes")!=std::string::npos?why:std::string(p.name)+" ("+hex(p.rva)+") differs from build 13300582";
#else
        std::vector<uint8_t> got(p.bytes.size());
        if(!codepins::read(s,s.base+p.rva,got.data(),got.size()))return std::string(p.name)+" is not readable";
#endif
    }
    return {};}
bool xboxBuild(const discovery::Sampler& s){
#ifndef MUTANT_UINATIVE_BUILD_ANY
    return codepins::buildName(s)=="xbox";
#else
    (void)s;return true;
#endif
}
// The Xbox build's HUD layer: virtual functions 10 (add a draw root) and 11 (remove one), whose bodies are the pinned build's
// 0x36fc1b0 and 0x3700820 with the layer's index and canvas read from the object (see ui_native.h).
const std::vector<codepins::OnlyPin>& xboxPins(){
    static const std::vector<codepins::OnlyPin> p={
        {"HUD layer add root (vtable slot 10)",image::BuildOnly{"xbox",0x325df70},   // = XboxLayerAdd (ui_native.h): written out for tools/buildmap.py
         {0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x41,0x28,0x48,0x8b,0xf2,0x48,0x63,0x98,0xb0,0x00,0x00,0x00,0x48,0xc1,0xe3}},
        {"HUD layer remove root (vtable slot 11)",image::BuildOnly{"xbox",0x325dff0},   // = XboxLayerRemove
         {0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x59,0x30,0x45,0x33,0xd2,0x48,0x8b,0x41,0x28,0x48,0x81,0xc3,0x58,0x1e,0x00,0x00,0x48,0x63,0x88,0xb0,0x00,0x00,0x00,0x48}}};
    return p;}
std::string checkXboxPins(const discovery::Sampler& s){
    if(!xboxBuild(s))return {};
#ifndef MUTANT_UINATIVE_XBOX_PINS_ANY
    for(const auto& p:xboxPins())if(auto why=codepins::compare(s,p);!why.empty())return why;
#endif
    return {};}

// ---- Readers ----
std::optional<uint64_t> controller(const discovery::Sampler& s,mod::ImageBase,std::string& why){
    const auto l=localplayer::resolve(s);   // player 0 of the manager's list, the HUD's and the controller's owner
    if(!l.record){why=!l.manager?"no player manager":!l.list?"the player list does not read":"no player 0";return std::nullopt;}
    const auto link=ptrAt(s,l.record+PlayerLink);if(!link){why="no player link (+0x70)";return std::nullopt;}
    const auto c=ptrAt(s,*link+LinkController);if(!c||*c<ControllerBack){why="no controller (+0x330)";return std::nullopt;}
    return *c-ControllerBack;}
std::optional<uint64_t> canvas(const discovery::Sampler& s,mod::ImageBase,std::string& why){
    const auto l=localplayer::resolve(s);
    if(!l.record){why=!l.manager?"no player manager":!l.list?"the player list does not read":"no player 0";return std::nullopt;}
    const auto V=ptrAt(s,l.record+PlayerView);if(!V){why="no player view";return std::nullopt;}
    const auto H=ptrAt(s,*V+ViewHud);if(!H){why="no HUD menu";return std::nullopt;}
    return H;}
std::optional<uint64_t> hudLogic(const discovery::Sampler& s,mod::ImageBase base,uint64_t vtable,std::string& why){
    const auto H=canvas(s,base,why);if(!H)return std::nullopt;
    const auto c=rd<int32_t>(s,*H+HudLogicCount);const auto a=ptrAt(s,*H+HudLogics);
    if(!c||*c<0||*c>512||(*c&&!a)){why="the HUD logic array does not read";return std::nullopt;}
    for(int32_t i=0;i<*c;++i){const auto L=ptrAt(s,*a+8ull*uint64_t(i));if(!L)continue;const auto v=rd<uint64_t>(s,*L);if(v&&*v==base+vtable)return L;}
    why="no HUD logic with vtable "+hex(vtable)+" among "+std::to_string(*c);return std::nullopt;}
bool trackerShown(const discovery::Sampler& s,mod::ImageBase base,Tracker& at){
    // A load or a death puts another HUD there, and the old list stays readable with its last state for a long time: the strip was drawn over the
    // game's list from then on (live gs31). So the place in the HUD of now has to name it, not only its own memory look like one.
    std::string why;const auto H=canvas(s,base,why);const auto a=H?ptrAt(s,*H+HudLogics):std::nullopt;const auto n=H?rd<int32_t>(s,*H+HudLogicCount):std::nullopt;
    if(!a||!*a||!n||*n<0||*n>512){at={};return false;}
    const auto is=[&](int32_t i){return ptrAt(s,*a+8ull*uint64_t(i)).value_or(0);};
    const auto list=[&](uint64_t l){return l&&rd<uint64_t>(s,l).value_or(0)==base+TrackerVtable;};
#ifndef MUTANT_UINATIVE_TRACKER_STALE
    if(at.logic&&(at.index>=*n||is(at.index)!=at.logic||!list(at.logic)))at={};
#else
    if(at.logic&&!list(at.logic))at={};
#endif
    for(int32_t i=0;!at.logic&&i<*n;++i)if(const auto l=is(i);list(l))at={l,i};
#ifdef MUTANT_UINATIVE_TRACKER_WIDE
    return at.logic&&rd<int32_t>(s,at.logic+TrackerState).value_or(0)>0;
#elif !defined(MUTANT_UINATIVE_TRACKER_ANY)
    return at.logic&&rd<uint8_t>(s,at.logic+TrackerState).value_or(0)>0;
#else
    return at.logic!=0;
#endif
}
namespace {std::atomic<bool> boxedText{true};}
uint64_t textResourceWithStyle(const discovery::Sampler& s,mod::ImageBase base,uint64_t H,const std::string& style,std::vector<std::string>* names){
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
#ifndef MUTANT_UINATIVE_STYLE_ANY
                            if(style==b)
#endif
                                return *res;}}}
                const auto k=rd<int32_t>(s,el+ElChildCount);const auto kids=ptrAt(s,el+ElChildren);
                if(!k||*k<=0||*k>4096||!kids||depth+1>MaxHudDepth)continue;
                for(int32_t i=*k-1;i>=0;--i){const auto c=ptrAt(s,*kids+8ull*uint64_t(i));if(c)stack.push_back({*c,depth+1});}}}}
    return 0;}
void setBoxedText(bool on){boxedText.store(on);}
uint64_t textOf(const discovery::Sampler& s,uint64_t root){
    const auto n=rd<int32_t>(s,root+ElChildCount);const auto data=ptrAt(s,root+ElChildren);
#ifndef MUTANT_UINATIVE_TEXT_ROOT
    if(n&&*n>0&&data){const auto c=ptrAt(s,*data);if(c&&*c)return *c;}
#else
    (void)n;(void)data;
#endif
    return root;}
uint64_t gameRoot(const discovery::Sampler& s,uint64_t H){
    const auto own=ptrAt(s,H+CanvasRoot);if(own&&rootListed(s,H,0,*own))return *own;
    const auto n=rd<int32_t>(s,H+CanvasRoots);const auto data=ptrAt(s,H+CanvasRoots+8);
    return n&&*n>0&&data?ptrAt(s,*data).value_or(0):0;}
bool rootListed(const discovery::Sampler& s,uint64_t H,int layer,uint64_t el){
    if(layer<0||layer>=Layers||!el)return false;
    const uint64_t a=H+CanvasRoots+LayerStride*uint64_t(layer);const auto n=rd<int32_t>(s,a);const auto data=ptrAt(s,a+8);
    if(!n||*n<=0||*n>4096||!data)return false;
    for(int32_t i=0;i<*n;++i){const auto v=rd<uint64_t>(s,*data+8ull*uint64_t(i));
#ifndef MUTANT_UINATIVE_LISTED
        if(v&&*v==el)return true;}
#else
        if(v)return true;}
#endif
    return false;}

// ---- Windows: the tap and the calls ----
#ifdef _WIN32
namespace {
namespace hk {
std::mutex code;bool in=false;
std::atomic<HudTap> tap{nullptr};std::atomic<void*> tapCtx{nullptr};
std::atomic<HudTap> lab{nullptr};std::atomic<void*> labCtx{nullptr};
}
// The info log's pre-update slot (codepatch.h): put back when shutdown() runs, unless someone else wrote it since.
codepatch::Group& hudSlot(){static codepatch::Group g("ui hud");return g;}
void preUpdate(uint64_t logic,uint64_t){
    try{if(const HudTap t=hk::tap.load(std::memory_order_acquire))t(hk::tapCtx.load(std::memory_order_acquire),logic);}catch(...){}
    try{if(const HudTap t=hk::lab.load(std::memory_order_acquire))t(hk::labCtx.load(std::memory_order_acquire),logic);}catch(...){}}
// The slot in (once); "" or why not. Called with hk::code held.
std::string slotIn(const discovery::Sampler& s){
    const mod::ImageBase b=s.base;const uint64_t slot=b+InfoLogVtable+PreUpdateSlot,mine=reinterpret_cast<uint64_t>(&preUpdate);
    uint64_t cur=0,update=0;if(!s.read(slot,&cur,8)||!s.read(b+InfoLogVtable+InfoLogUpdateSlot,&update,8))return "the info log's vtable does not read";
    if(update!=b+InfoLogUpdate)return "the info log's vtable is not the expected one";
    if(cur==mine){hk::in=true;return "";}
    if(cur!=b+PreUpdateOriginal)return "the pre-update slot holds "+hex(cur)+", not the game's";
    if(std::string why;!hudSlot().apply({codepatch::slot("pre-update slot",slot,mine)},why))return why;
    hk::in=true;return "";}
}
#endif
std::string hudTapOn(const discovery::Sampler& s,HudTap fn,void* ctx){
#ifndef _WIN32
    (void)s;(void)fn;(void)ctx;return "the HUD tap needs Windows";
#else
    std::lock_guard<std::mutex> g(hk::code);
    if(auto why=slotIn(s);!why.empty())return why;
    hk::tapCtx.store(ctx,std::memory_order_release);hk::tap.store(fn,std::memory_order_release);return "";
#endif
}
void hudTapOff(){
#ifdef _WIN32
    hk::tap.store(nullptr,std::memory_order_release);
#endif
}
std::string labTapOn(const discovery::Sampler& s,HudTap fn,void* ctx){
#ifndef _WIN32
    (void)s;(void)fn;(void)ctx;return "the HUD tap needs Windows";
#else
    std::lock_guard<std::mutex> g(hk::code);
    if(auto why=slotIn(s);!why.empty())return why;
    hk::labCtx.store(ctx,std::memory_order_release);hk::lab.store(fn,std::memory_order_release);return "";
#endif
}
void labTapOff(){
#ifdef _WIN32
    hk::lab.store(nullptr,std::memory_order_release);
#endif
}
bool shutdown(){
#ifndef _WIN32
    return false;
#else
    std::lock_guard<std::mutex> g(hk::code);bool any=false;
    try{if(hk::in){hudSlot().restore();hk::in=false;any=true;}}catch(...){}
    hk::tap.store(nullptr);hk::lab.store(nullptr);
    return any;
#endif
}
// The draw roots of one layer: the pinned build's helpers take (canvas, layer index, element). The Xbox build's are the HUDLayer
// slots, which read the canvas and the index from the layer object: a stand-in with just those two fields (ui_native.h).
XboxLayer::XboxLayer(uint64_t H,int layer){
#ifndef MUTANT_UINATIVE_LAYER_SWAP
    resource=reinterpret_cast<uint64_t>(resourceBody);canvas=H;
#else
    resource=H;canvas=reinterpret_cast<uint64_t>(resourceBody);
#endif
    const int32_t i=layer;std::memcpy(resourceBody+XboxLayerIndex,&i,4);}
static_assert(offsetof(XboxLayer,resource)==XboxLayerResource&&offsetof(XboxLayer,canvas)==XboxLayerCanvas,"the Xbox layer stand-in");
void addRoot(const discovery::Sampler& s,uint64_t H,int layer,uint64_t el){
    if(xboxBuild(s)){XboxLayer l(H,layer);reinterpret_cast<void(*)(void*,uint64_t)>(s.base.only(XboxLayerAdd))(&l,el);return;}
    reinterpret_cast<void(*)(uint64_t,int32_t,uint64_t)>(s.base+AddRootRva)(H,layer,el);}
void removeRoot(const discovery::Sampler& s,uint64_t H,int layer,uint64_t el){
    if(xboxBuild(s)){XboxLayer l(H,layer);reinterpret_cast<void(*)(void*,uint64_t)>(s.base.only(XboxLayerRemove))(&l,el);return;}
    reinterpret_cast<void(*)(uint64_t,int32_t,uint64_t)>(s.base+RemoveRootRva)(H,layer,el);}
void emptyText(const discovery::Sampler& s,void* text){
    if(xboxBuild(s)){static const char16_t none[1]={0};reinterpret_cast<void(*)(void*,const char16_t*)>(s.base+MakeStringRva)(text,none);return;}
    reinterpret_cast<void(*)(void*)>(s.base+EmptyStringRva)(text);}
Calls calls(const discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("the HUD text calls need Windows");
#else
    if(const auto why=checkPinList(s,s.base,playerPins());!why.empty())throw std::runtime_error(why);
    if(const auto why=checkXboxPins(s);!why.empty())throw std::runtime_error(why);
    const mod::ImageBase b=s.base;
    using StrFn=void(*)(void*,const char16_t*);using ReleaseFn=void(*)(void*);using SetTextFn=void(*)(uint64_t,void*);
    const auto make=reinterpret_cast<StrFn>(b+MakeStringRva);const auto release=reinterpret_cast<ReleaseFn>(b+ReleaseRva);
    Calls n;
    n.setText=[b,make,release](uint64_t el,const std::u16string& t){alignas(16) unsigned char str[16]{};make(str,t.c_str());reinterpret_cast<SetTextFn>(b+SetTextRva)(el,str);release(str);};
    n.makeText=[b](uint64_t H,uint64_t stock,const std::vector<Write>& ws)->uint64_t{
        auto build=[&](uint64_t from)->uint64_t{
            void* p=codepatch::dataPages(TextResSize);if(!p)return 0;const uint64_t r=reinterpret_cast<uint64_t>(p);
            reinterpret_cast<void(*)(uint64_t)>(b+TextResCtorRva)(r);
            for(const auto& w:ws)std::memcpy(reinterpret_cast<void*>(r+w.offset),w.bytes.data(),w.bytes.size());
            uint64_t tf=0;std::memcpy(&tf,reinterpret_cast<const void*>(from+TrTypeface),8);
            std::memcpy(reinterpret_cast<void*>(r+TrTypeface),&tf,8);if(tf)InterlockedIncrement(reinterpret_cast<volatile LONG*>(tf+ObjRefs));
            reinterpret_cast<void(*)(uint64_t,uint64_t)>(b+StringCopyRva)(r+TrStyle,from+TrStyle);
            return r;};
        const uint64_t r=build(stock);if(!r)return 0;
        const auto factory=reinterpret_cast<uint64_t(*)(uint64_t,uint64_t,uint64_t)>(b+FactoryRva);
        if(!boxedText.load())return factory(r,H,0);
        // Our own layer holding the text: its children array is {count,capacity,data} at +0x68 (the factory reads it that way).
        void* lp=codepatch::dataPages(LayerResSize);void* ap=codepatch::dataPages(16);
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
    const discovery::Sampler* sp=&s;   // the sampler outlives the calls (the runtime's)
    n.addRoot=[sp](uint64_t H,int layer,uint64_t el){addRoot(*sp,H,layer,el);};
    n.removeRoot=[sp](uint64_t H,int layer,uint64_t el){removeRoot(*sp,H,layer,el);};
    n.showElement=[b](uint64_t el,bool on,float fade){reinterpret_cast<void(*)(uint64_t,uint8_t,float)>(b+ShowElementRva)(el,on?1:0,fade);};
    return n;
#endif
}
}
