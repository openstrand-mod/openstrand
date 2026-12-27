// ui_native.h on fake memory: the pin check, a draw root's listing, the text inside our own layer, and the text resource
// found by its style name (the look the story display borrows).
#define TEST_LABEL "ui_native"
#include "ui_native.h"
#include "../common/test_support.h"
#include "xboxpins_test.h"
#include <cstring>
#include <memory>
using namespace mod::uinative;
namespace {
constexpr uint64_t Image=0x140000000ULL;
struct World:testsup::Memory {
    mod::discovery::Sampler sampler() const {return mod::discovery::Sampler(reader(),Image);}
    // Element e: vtable, children, resource.
    void el(uint64_t e,uint64_t vt,const std::vector<uint64_t>& kids,uint64_t res=0){
        put<uint64_t>(e,vt);put<int32_t>(e+ElChildCount,int32_t(kids.size()));put<uint64_t>(e+ElChildren,e+0x800);
        for(size_t i=0;i<kids.size();++i)put<uint64_t>(e+0x800+8*i,kids[i]);
        put<uint64_t>(e+ElResource,res);}
    void roots(uint64_t H,int layer,const std::vector<uint64_t>& els){
        const uint64_t a=H+CanvasRoots+LayerStride*uint64_t(layer),data=H+0x900+0x100*uint64_t(layer);
        put<int32_t>(a,int32_t(els.size()));put<uint64_t>(a+8,data);
        for(size_t i=0;i<els.size();++i)put<uint64_t>(data+8*i,els[i]);}
    void style(uint64_t res,uint64_t text,const char* name){
        put<uint64_t>(res+TrStyle,text);char b[24]{};std::strncpy(b,name,sizeof b-1);put_bytes(text,b,sizeof b);}
};
void pinCheck(){
    World w;auto s=w.sampler();
    CHECK(!checkPinList(s,Image,playerPins()).empty());                        // nothing readable
    for(const auto& p:playerPins())for(size_t i=0;i<p.bytes.size();++i)w.put<uint8_t>(Image+p.rva+i,p.bytes[i]<0?uint8_t(0x5a):uint8_t(p.bytes[i]));
    CHECK(checkPinList(s,Image,playerPins()).empty());
    const auto& first=playerPins().front();w.put<uint8_t>(Image+first.rva,uint8_t(first.bytes[0]^0xff));
    const auto why=checkPinList(s,Image,playerPins());CHECK(why.find(first.name)!=std::string::npos&&why.find("differs")!=std::string::npos);
    // Every call the HUD text and the dialogues make is pinned.
    for(uint64_t rva:{MakeStringRva,ReleaseRva,SetTextRva,TextResCtorRva,StringCopyRva,FactoryRva,AddRootRva,RemoveRootRva,ShowElementRva,PreUpdateOriginal,
                      OpenPageRva,MenuResourceRva,CopyRecordRva,FactContextRva,SetFactRva,LockAllRva,UnlockRva}){
        bool found=false;for(const auto& p:playerPins())found=found||p.rva==rva;CHECK(found);}
}
void listed(){
    World w;auto s=w.sampler();const uint64_t H=0x36000000ULL,A=0x36100000ULL,B=0x36101000ULL;
    w.roots(H,0,{A});w.roots(H,1,{});
    CHECK(rootListed(s,H,0,A)&&!rootListed(s,H,1,A)&&!rootListed(s,H,0,B));
    CHECK(!rootListed(s,H,2,A)&&!rootListed(s,H,0,0));
    // The game's own root: the canvas's, when it is drawn; else the first of the normal layer (ours are added after it).
    w.roots(H,0,{A,B});CHECK(gameRoot(s,H)==A);w.put<uint64_t>(H+CanvasRoot,B);CHECK(gameRoot(s,H)==B);
    w.put<uint64_t>(H+CanvasRoot,0x36102000ULL);CHECK(gameRoot(s,H)==A);w.roots(H,0,{});CHECK(gameRoot(s,H)==0);
}
void boxed(){
    World w;auto s=w.sampler();const uint64_t Root=0x36200000ULL,Text=0x36201000ULL,Bare=0x36202000ULL;
    w.el(Root,Image+0x3f1bba8,{Text});w.el(Text,Image+HudTextVtable,{});w.el(Bare,Image+HudTextVtable,{});
    CHECK(textOf(s,Root)==Text);    // our layer: the text is its one child
    CHECK(textOf(s,Bare)==Bare);    // a bare text: itself
}
void looks(){
    World w;auto s=w.sampler();
    const uint64_t H=0x37000000ULL,L=0x37100000ULL,Info=0x37101000ULL,Tracker=0x37102000ULL,Loop=0x37103000ULL;
    const uint64_t InfoRes=0x37200000ULL,TrackerRes=0x37201000ULL;
    w.el(L,Image+0x3f1bba8,{Info,Loop});w.el(Info,Image+HudTextVtable,{},InfoRes);w.el(Loop,Image+0x3f1bcf0,{L,Tracker});   // Loop lists L again: a cycle
    w.el(Tracker,Image+HudTextVtable,{},TrackerRes);
    w.style(InfoRes,0x37300000ULL,"infolog");w.style(TrackerRes,0x37301000ULL,"dropshadow");
    w.roots(H,0,{});w.roots(H,1,{L});
    std::vector<std::string> names;
    CHECK(textResourceWithStyle(s,Image,H,"dropshadow",&names)==TrackerRes);
    CHECK(names.size()==2&&names[0]=="infolog"&&names[1]=="dropshadow");
    CHECK(textResourceWithStyle(s,Image,H,"infolog")==InfoRes);
    CHECK(textResourceWithStyle(s,Image,H,"none")==0);
}
// The Xbox app's build (docs/design/xbox.md): the pins that name its own bytes, the ones it has no function for, the HUD layer
// slots that take the place of the draw-root helpers, and the stand-in layer they run on.
void xboxBuildPins(){
    mod::codepins::Table named;std::vector<const Pin*> absent;
    for(const auto& p:playerPins()){
        if(p.builds.empty())continue;
        if(p.builds[0].bytes.empty())absent.push_back(&p);else named.push_back(p);}
    CHECK(named.size()==13);
    CHECK(mod::xboxpins::problems(named).empty());
    // Code that build has no function for (inlined): not checked there, not found on a build that lacks it by accident.
    CHECK(absent.size()==5);
    bool root=false,empty=false,fact=false;
    for(const auto* p:absent){root=root||p->rva==AddRootRva||p->rva==RemoveRootRva;empty=empty||p->rva==EmptyStringRva;fact=fact||p->rva==FactContextRva||p->rva==SetFactRva;}
    CHECK(root&&empty&&fact);
    for(const auto* p:absent){
        auto img=std::make_unique<mod::fakexbox::Image>();
        CHECK(checkPinList(img->sampler,img->sampler.base,{*p}).empty());      // left out there
        World w;auto s=w.sampler();
        CHECK(!checkPinList(s,Image,{*p}).empty());                              // checked on the pinned build
        CHECK(!mod::codepins::compare(img->sampler,*p).empty());                 // and refused by the pin's own rule
    }
    // A pin with Xbox bytes: the pinned bytes standing in the Xbox image are refused by the list's check too.
    {
        auto img=std::make_unique<mod::fakexbox::Image>();img->put(named);
        CHECK(checkPinList(img->sampler,img->sampler.base,named).empty());
        auto bad=named.front();bad.builds.clear();img->put(bad);
        const auto why=checkPinList(img->sampler,img->sampler.base,named);
        CHECK(!why.empty()&&why.find(bad.name)!=std::string::npos);
    }
}
void xboxLayerSlots(){
    CHECK(xboxPins().size()==2);
    {World w;auto s=w.sampler();CHECK(!xboxBuild(s)&&checkXboxPins(s).empty());}   // the pinned build: nothing to check
    auto img=std::make_unique<mod::fakexbox::Image>();
    CHECK(xboxBuild(img->sampler));
    CHECK(!checkXboxPins(img->sampler).empty());                                    // the slots are not there
    for(const auto& p:xboxPins())for(size_t i=0;i<p.bytes.size();++i)img->mem[p.at.rva+i]=uint8_t(p.bytes[i]);
    CHECK(checkXboxPins(img->sampler).empty());
    const auto& second=xboxPins()[1];img->mem[second.at.rva+3]^=0xff;
    const auto why=checkXboxPins(img->sampler);CHECK(why.find(second.name)!=std::string::npos);
    // The places are the build's own offsets, not mapped pinned RVAs.
    CHECK(img->sampler.base.only(XboxLayerAdd)==img->sampler.base.address()+0x325df70);
    CHECK(img->sampler.base.only(XboxDecideSlot)==img->sampler.base.address()+0x4af9018);
    {World w;auto s=w.sampler();CHECK(s.base.only(XboxLayerAdd)!=s.base.address()+0x325df70);}
}
void standInLayer(){
    // The HUD layer's add and remove read the canvas at +0x30 and the layer's resource at +0x28, whose +0xb0 is the layer index.
    XboxLayer l(0x36000000ULL,1);
    uint64_t resource=0,canvas=0;int32_t index=-1;
    std::memcpy(&resource,reinterpret_cast<const uint8_t*>(&l)+XboxLayerResource,8);std::memcpy(&canvas,reinterpret_cast<const uint8_t*>(&l)+XboxLayerCanvas,8);
    CHECK(canvas==0x36000000ULL);
    CHECK(resource!=0&&resource!=canvas);
    std::memcpy(&index,reinterpret_cast<const void*>(resource+XboxLayerIndex),4);
    CHECK(index==1);
    XboxLayer other(0x37000000ULL,0);std::memcpy(&index,other.resourceBody+XboxLayerIndex,4);CHECK(index==0);
}
// The game's list of orders: found once, its state read every time, found again after a load put another HUD there.
void tracker(){
    World w;auto s=w.sampler();Tracker at;CHECK(!trackerShown(s,Image,at)&&!at.logic);
    const uint64_t M=0x38000000ULL,P=0x38001000ULL,V=0x38002000ULL,H=0x38003000ULL,A=0x38004000ULL,L=0x38005000ULL,L2=0x38007000ULL;
    w.put<uint64_t>(Image+PlayerManager,M);w.put<int32_t>(M+ManagerCount,1);w.put<uint64_t>(M+ManagerList,M+0x800);w.put<uint64_t>(M+0x800,P);
    w.put<uint32_t>(P+PlayerNumber,0);w.put<uint64_t>(P+PlayerView,V);w.put<uint64_t>(V+ViewHud,H);
    w.put<int32_t>(H+HudLogicCount,1);w.put<uint64_t>(H+HudLogics,A);w.put<uint64_t>(A,L);
    w.put<uint64_t>(L,Image+TrackerVtable);w.put<int32_t>(L+TrackerState,0);
    CHECK(!trackerShown(s,Image,at)&&at.logic==L);                          // MUTANT_UINATIVE_TRACKER_ANY
    w.put<uint32_t>(L+TrackerState,0x1f7f0100u);CHECK(!trackerShown(s,Image,at));   // MUTANT_UINATIVE_TRACKER_WIDE: one byte is the state, the rest whatever lay there (live gs32)
    w.put<uint32_t>(L+TrackerState,0xff7f0104u);CHECK(trackerShown(s,Image,at));
    w.put<uint64_t>(L,Image+0x10);w.put<uint64_t>(A,L2);w.put<uint64_t>(L2,Image+TrackerVtable);w.put<int32_t>(L2+TrackerState,0);
    CHECK(!trackerShown(s,Image,at)&&at.logic==L2);
    // Another HUD, and the old list still lies there with its state, as it does after a load: the HUD of now is what counts.
    const uint64_t H3=0x3800a000ULL,A3=0x3800b000ULL,L3=0x3800c000ULL,O=0x3800e000ULL;w.put<int32_t>(L2+TrackerState,4);CHECK(trackerShown(s,Image,at));
    w.put<uint64_t>(V+ViewHud,H3);w.put<int32_t>(H3+HudLogicCount,2);w.put<uint64_t>(H3+HudLogics,A3);w.put<uint64_t>(A3,O);w.put<uint64_t>(A3+8,L3);
    w.put<uint64_t>(O,Image+0x10);w.put<uint64_t>(L3,Image+TrackerVtable);w.put<int32_t>(L3+TrackerState,0);
    CHECK(!trackerShown(s,Image,at)&&at.logic==L3&&at.index==1);      // MUTANT_UINATIVE_TRACKER_STALE
    w.put<int32_t>(L3+TrackerState,1);CHECK(trackerShown(s,Image,at));
    w.put<uint64_t>(V+ViewHud,0);CHECK(!trackerShown(s,Image,at)&&!at.logic);   // no HUD at all
}
}
int main(){
    tracker();pinCheck();listed();boxed();looks();xboxBuildPins();xboxLayerSlots();standInLayer();
    if(failures){std::fprintf(stderr,"ui_native oracle: %u failures\n",failures);return 1;}
    std::puts("ui_native oracle: PASS");return 0;
}
