// The UI probe (uiprobe.h) on fake memory: the parser and its refusals, the text conversion, the pins, the operation-guide
// resource image, the readers (UI strings, the HUD-logic chain, the tracker lines, the DataSource tree), the timer's life
// against a fake TimerHUD, the tracker set's element check, the input bit diff and the memory scan. One mutant per
// protection (Makefile UIPROBE_MUTANTS).
#include "uiprobe.h"
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>
#include "../common/test_support.h"
#include "xboxpins_test.h"
#include "fakexbox.h"
#include <memory>
using namespace mod::uiprobe;
namespace {
constexpr uint64_t Image=0x140000000ULL,Hub=0x20000000ULL,TimerObj=0x21000000ULL,TimerArr=0x21001000ULL,Entry=0x21002000ULL,Entry2=0x21003000ULL;
constexpr uint64_t DlgObj=0x34000000ULL,PauseInfo=0x34001000ULL,Top=0x34002000ULL;
struct World {
    std::map<uint64_t,std::vector<uint8_t>> pages;
    uint8_t* at(uint64_t a){auto& p=pages[a&~0xfffULL];if(p.empty())p.resize(0x1000);return p.data()+(a&0xfff);}
    template<class T> void put(uint64_t a,T v){for(size_t i=0;i<sizeof v;++i)*at(a+i)=reinterpret_cast<const uint8_t*>(&v)[i];}
    template<class T> T get(uint64_t a){T v{};read(a,&v,sizeof v);return v;}
    bool read(uint64_t a,void* out,size_t n) const {
        for(size_t i=0;i<n;++i){auto p=pages.find((a+i)&~0xfffULL);if(p==pages.end())return false;static_cast<uint8_t*>(out)[i]=p->second[(a+i)&0xfff];}
        return true;}
    void ustring(uint64_t holder,uint64_t data,const std::u16string& t){
        put<uint64_t>(holder,data);put<int32_t>(data,1);put<int32_t>(data+8,int32_t(t.size()));
        for(size_t i=0;i<t.size();++i)put<char16_t>(data+0x10+2*i,t[i]);}
};
struct Rig {
    World w;mod::discovery::Sampler s{[this](uint64_t a,void* o,size_t n){return w.read(a,o,n);},Image};
    Lab lab;int adds=0,shows=0,hides=0,removes=0,writes=0,texts=0,guideShows=0;
    int freed=0,hooks=0,made=0,childRemoves=0,roots=0,unroots=0,shownEls=0,hiddenEls=0,restores=0,locks=0,unlocks=0,quits=0,pauseMenus=0;bool busyNow=false;uint64_t nextEl=0x31000000ULL;uint64_t nextAlloc=0x30000000ULL;std::vector<std::pair<uint64_t,float>> written;
    Rig(){
        w.put<uint64_t>(Image+HubGlobal,Hub);w.put<uint64_t>(Hub+HubTimer,TimerObj);
        for(auto off:TimerLists){w.put<int32_t>(TimerObj+off,0);w.put<uint64_t>(TimerObj+off+8,TimerArr+off*8);}
        Native n;
        n.caption=[](const std::u16string&,const std::u16string&){return true;};n.captionHide=[]{};
        n.info=[](const std::u16string&,uint8_t){return true;};
        n.timerAdd=[this](uint64_t T,uint32_t kind)->uint64_t{++adds;const uint64_t off=TimerLists[kind];const int32_t c=w.get<int32_t>(T+off);
            w.put<uint64_t>(TimerArr+off*8+8*uint64_t(c),Entry);w.put<int32_t>(T+off,c+1);w.put<uint8_t>(Entry+EntryKind,uint8_t(kind));w.put<int32_t>(Entry,1);return Entry;};
        n.timerText=[this](uint64_t,const std::u16string&){++texts;};
        n.timerShow=[this](uint64_t,bool on){on?++shows:++hides;};
        // 0x30c7650: out of the list, the list's reference dropped; at 0 the entry is freed (freedLive counts a free while
        // the probe still had it).
        n.timerRemove=[this](uint64_t e){++removes;for(auto off:TimerLists){const int32_t c=w.get<int32_t>(TimerObj+off);
            for(int32_t i=0;i<c;++i)if(w.get<uint64_t>(TimerArr+off*8+8*uint64_t(i))==e){w.put<int32_t>(TimerObj+off,c-1);
                const int32_t refs=w.get<int32_t>(e)-1;w.put<int32_t>(e,refs);if(refs<=0)++freed;}}};
        n.timerHold=[this](uint64_t e){w.put<int32_t>(e,w.get<int32_t>(e)+1);};
        n.writeF32=[this](uint64_t a,float v){++writes;written.push_back({a,v});w.put<float>(a,v);return true;};
        n.allocate=[this](size_t b){const uint64_t a=nextAlloc;nextAlloc+=(b+0xfff)&~0xfffULL;return a;};
        n.writeBytes=[this](uint64_t a,const std::vector<uint8_t>& v){for(size_t i=0;i<v.size();++i)w.put<uint8_t>(a+i,v[i]);return true;};
        n.guideShow=[this](uint64_t){++guideShows;};n.guideHide=[](uint64_t){};
        n.setText=[this](uint64_t el,const std::u16string& t){++texts;w.ustring(el+TextString,0x2f000000ULL+(el&0xffff)*0x100,t);};
        n.subtitle=[](const std::u16string&,float){};
        n.regions=[]{return std::vector<Region>{};};
        n.hudHook=[this](Hud*){++hooks;return std::string();};
        // As the game's: constructed visible with ancestors visible, fade 0 (HUDElement ctor 0x36fa920), opacity and alpha 1.
        n.makeText=[this](uint64_t H,uint64_t,const std::vector<Write>&)->uint64_t{++made;const uint64_t el=nextEl;nextEl+=0x1000;w.put<uint64_t>(el,Image+HudTextVtable);w.put<uint64_t>(el+ElCanvas,H);
            w.put<uint8_t>(el+ElVisible,1);w.put<uint8_t>(el+ElAncestorsVisible,1);w.put<float>(el+ElFade,0.f);w.put<float>(el+ElAlpha,1.f);w.put<float>(el+ElOpacity,1.f);w.put<uint64_t>(el+ElParent,0);return el;};
        // 0x36fb8b0: a child of parent, its ancestors' visibility and fade from the parent (0x36fb8d0).
        n.cloneElement=[this](uint64_t parent,uint64_t)->uint64_t{++made;const uint64_t el=nextEl;nextEl+=0x1000;w.put<uint64_t>(el,Image+HudTextVtable);w.put<uint64_t>(el+ElCanvas,w.get<uint64_t>(parent+ElCanvas));
            const bool pv=w.get<uint8_t>(parent+ElVisible)&&w.get<uint8_t>(parent+ElAncestorsVisible);
            w.put<uint8_t>(el+ElVisible,1);w.put<uint8_t>(el+ElAncestorsVisible,pv);w.put<float>(el+ElFade,pv?1.f:0.f);w.put<float>(el+ElAlpha,1.f);w.put<float>(el+ElOpacity,1.f);w.put<uint64_t>(el+ElParent,parent);
            const int32_t c=w.get<int32_t>(parent+ElChildCount);w.put<uint64_t>(w.get<uint64_t>(parent+ElChildren)+8*uint64_t(c),el);w.put<int32_t>(parent+ElChildCount,c+1);return el;};
        n.removeChild=[this](uint64_t parent,int i){++childRemoves;const int32_t c=w.get<int32_t>(parent+ElChildCount);const uint64_t d=w.get<uint64_t>(parent+ElChildren);
            for(int32_t k=i;k+1<c;++k)w.put<uint64_t>(d+8*uint64_t(k),w.get<uint64_t>(d+8*uint64_t(k+1)));
            w.put<int32_t>(parent+ElChildCount,c-1);};
        n.setPosition=[this](uint64_t el,float x,float y){w.put<float>(el+ElPosition,x);w.put<float>(el+ElPosition+4,y);};
        n.setSize=[this](uint64_t el,float x,float y){w.put<float>(el+ElSize,x);w.put<float>(el+ElSize+4,y);};
        n.addRoot=[this](uint64_t H,int L,uint64_t el){++roots;const uint64_t a=H+CanvasRoots+LayerStride*uint64_t(L);const int32_t c=w.get<int32_t>(a);uint64_t data=w.get<uint64_t>(a+8);
            if(!data){data=0x32000000ULL+0x10000*uint64_t(L)+(H&0xff000);w.put<uint64_t>(a+8,data);}
            w.put<uint64_t>(data+8*uint64_t(c),el);w.put<int32_t>(a,c+1);};
        n.removeRoot=[this](uint64_t H,int L,uint64_t el){++unroots;const uint64_t a=H+CanvasRoots+LayerStride*uint64_t(L);const int32_t c=w.get<int32_t>(a);const uint64_t data=w.get<uint64_t>(a+8);
            for(int32_t i=0;i<c;++i)if(w.get<uint64_t>(data+8*uint64_t(i))==el){for(int32_t k=i;k+1<c;++k)w.put<uint64_t>(data+8*uint64_t(k),w.get<uint64_t>(data+8*uint64_t(k+1)));w.put<int32_t>(a,c-1);return;}};
        // 0x37028c0: nothing when +0x70 already says so; with the ancestors visible a zero fade time sets the fade at once.
        n.showElement=[this](uint64_t el,bool on,float){on?++shownEls:++hiddenEls;if(w.get<uint8_t>(el+ElVisible)==uint8_t(on))return;w.put<uint8_t>(el+ElVisible,uint8_t(on));
            if(w.get<uint8_t>(el+ElAncestorsVisible))w.put<float>(el+ElFade,on?1.f:0.f);};
        n.busy=[this]{return busyNow;};
        n.dialogOpen=[this](Dialog* d,const std::vector<std::u16string>& rows,const std::u16string&,bool){d->want(rows);w.put<uint8_t>(DlgObj+DlgUp,1);w.put<uint64_t>(Hub+HubMenuPending,DlgObj);return std::string();};
        n.dialogRestore=[this]{++restores;};
        n.quitMenu=[this]{++quits;};
        n.pauseMenu=[this]{++pauseMenus;if(!busyNow)w.put<uint64_t>(Hub+HubMenuPending,PauseInfo);};
        n.lock=[this](uint64_t pc,uint32_t id,bool,const std::array<uint32_t,InputWords>&){++locks;w.put<uint32_t>(pc+LockSlots,id);w.put<uint8_t>(pc+LockSlots+LockInUse,1);};
        n.unlock=[this](uint64_t pc,uint32_t){++unlocks;w.put<uint8_t>(pc+LockSlots+LockInUse,0);};
        n.writeU8=[this](uint64_t a,uint8_t v){w.put<uint8_t>(a,v);return true;};
        w.put<uint64_t>(Hub+HubDialog,DlgObj);w.put<uint8_t>(DlgObj+DlgUp,0);w.put<uint64_t>(Hub+HubMenuPending,0);w.put<uint64_t>(Hub+HubMenuCurrent,0);
        lab.bind(n);}
    // Player 0 with its view's HUD canvas H and its controller PC.
    void player(uint64_t H,uint64_t PC=0x35000000ULL){
        const uint64_t M=0x23000000ULL,P=0x23001000ULL,V=0x23002000ULL,Link=0x23006000ULL;
        w.put<uint64_t>(Image+PlayerManager,M);w.put<int32_t>(M+ManagerCount,1);w.put<uint64_t>(M+ManagerList,M+0x800);w.put<uint64_t>(M+0x800,P);
        w.put<uint32_t>(P+PlayerNumber,0);w.put<uint64_t>(P+PlayerView,V);w.put<uint64_t>(V+ViewHud,H);
        w.put<uint64_t>(P+PlayerLink,Link);w.put<uint64_t>(Link+LinkController,PC+ControllerBack);
        for(int i=0;i<LockCount;++i)w.put<uint8_t>(PC+LockSlots+LockStride*uint64_t(i)+LockInUse,0);}
    Frame frame(double now=0,uint64_t world=7,bool in=true){Frame f;f.s=&s;f.base=Image;f.world=world;f.inWorld=in;f.now=now;f.position=std::array<double,3>{1,2,3};return f;}
    std::vector<std::string> say(const std::string& line,const Frame& f){const auto c=parse(line+" S1","S1");if(!c)return {"PARSE FAILED"};return lab.run(*c,f);}
};
bool has(const std::vector<std::string>& v,const std::string& part){for(const auto& l:v)if(l.find(part)!=std::string::npos)return true;return false;}
}

static void testParse(){
    CHECK(parse("uiprobe state S1","S1"));
    CHECK(!parse("uiprobe state","S1"));
    CHECK(!parse("uiprobe state S2","S1"));
    CHECK(!parse("prompt state S1","S1"));
    const auto c=parse("uiprobe caption A <color name=red>B</color>  C S1","S1");
    CHECK(c&&c->verb==Verb::Caption&&c->text==u"A <color name=red>B</color>  C");
    const auto off=parse("uiprobe caption off S1","S1");CHECK(off&&off->mode==Mode::Off);
    const auto nl=parse("uiprobe caption one\\ntwo S1","S1");CHECK(nl&&nl->text==u"one\ntwo");
    CHECK(!parse("uiprobe caption bad\x01text S1","S1"));
    CHECK(!parse("uiprobe caption bad\xc3 S1","S1"));
    CHECK(!parse("uiprobe caption "+std::string(MaxText+1,'x')+" S1","S1"));
    const auto i=parse("uiprobe info 2 hello S1","S1");CHECK(i&&i->colour==2&&i->text==u"hello");
    CHECK(!parse("uiprobe info 16 S1","S1"));
    CHECK(parse("uiprobe info all S1","S1")->mode==Mode::All);
    const auto t=parse("uiprobe timer show 1 30 Finish early: 1/3 S1","S1");CHECK(t&&t->kind==1&&t->seconds==30&&t->text==u"Finish early: 1/3");
    CHECK(!parse("uiprobe timer show 2 30 S1","S1"));
    CHECK(!parse("uiprobe timer show 0 0 S1","S1"));
    CHECK(!parse("uiprobe timer show 0 9999 S1","S1"));
    const auto g=parse("uiprobe guide show 0xf3 1 10 Hold to agree S1","S1");CHECK(g&&g->function==0xf3&&g->style==1&&g->text==u"Hold to agree");
    CHECK(!parse("uiprobe guide show 0x14b 1 10 S1","S1"));
    CHECK(!parse("uiprobe guide show 0x10 3 10 S1","S1"));
    const auto ts=parse("uiprobe tracker set 2 1 Cases: you 2 S1","S1");CHECK(ts&&ts->mission==2&&ts->todo==1&&ts->text==u"Cases: you 2");
    CHECK(!parse("uiprobe tracker set 3 0 x S1","S1"));
    CHECK(!parse("uiprobe tracker set 0 0 S1","S1"));
    CHECK(parse("uiprobe tracker watch 20 S1","S1")->seconds==20);
    CHECK(parse("uiprobe ds find S1","S1")->address==OrdersVtable);
    CHECK(parse("uiprobe ds find 0x3e00000 S1","S1")->address==0x3e00000);
    const auto d=parse("uiprobe ds dump 0x22000000 50 S1","S1");CHECK(d&&d->address==0x22000000&&d->max==50);
    CHECK(!parse("uiprobe ds dump 0x22000000 0 S1","S1"));
    const auto sub=parse("uiprobe subtitle 3 hello world S1","S1");CHECK(sub&&sub->seconds==3&&sub->text==u"hello world");
    const auto sub2=parse("uiprobe subtitle hello S1","S1");CHECK(sub2&&sub2->seconds==5&&sub2->text==u"hello");
    CHECK(parse("uiprobe input 10 S1","S1")->mode==Mode::Watch);
    CHECK(!parse("uiprobe input 10 x S1","S1"));
    // UTF-8 beyond the BMP becomes a surrogate pair; the log form escapes the line feed.
    CHECK(utf16("\xf0\x9f\x98\x80")==std::u16string({char16_t(0xd83d),char16_t(0xde00)}));
    CHECK(utf8(u"a\nb\xe9")=="a\\nb\xc3\xa9");
}
static void testGate(){
    CHECK(*refusal(Gate{true,true}));
    CHECK(*refusal(Gate{false,false}));
    CHECK(!*refusal(Gate{true,false}));
}
static void testPins(){
    World w;mod::discovery::Sampler s([&w](uint64_t a,void* o,size_t n){return w.read(a,o,n);},Image);
    for(const auto& p:pins())for(size_t i=0;i<p.bytes.size();++i)w.put<uint8_t>(Image+p.rva+i,p.bytes[i]<0?uint8_t(0x5a):uint8_t(p.bytes[i]));
    CHECK(checkPins(s,Image).empty());
    w.put<uint8_t>(Image+TimerRemove+3,0x90);
    CHECK(!checkPins(s,Image).empty());
}
// The Xbox build: its own bytes at the places the map gives; the pins it has no function for are left out there.
static void testXboxPins(){
    mod::codepins::Table named;std::vector<const mod::codepins::Pin*> absent;
    for(const auto& p:pins()){
        if(p.builds.empty()||p.rva==mod::uinative::LockAllRva)continue;
        if(p.builds[0].bytes.empty())absent.push_back(&p);else named.push_back(p);}
    {auto why=mod::xboxpins::problems(named);if(!why.empty())fprintf(stderr,"%s\n",why.c_str());CHECK(why.empty());}
    bool timerRemove=false,guideShow=false,guideHide=false,clone=false,removeChild=false;
    for(const auto* p:absent){timerRemove=timerRemove||p->rva==TimerRemove;guideShow=guideShow||p->rva==GuideShowRva;guideHide=guideHide||p->rva==GuideHideRva;clone=clone||p->rva==CloneRva;removeChild=removeChild||p->rva==RemoveChildRva;}
    CHECK(timerRemove&&!guideShow&&!guideHide&&clone&&!removeChild);   // the guide functions have the Xbox build's own bytes   // the child remover has the Xbox build's own function
    auto img=std::make_unique<mod::fakexbox::Image>();img->put(named);
    bool infoLog=false,alloc1=false,purpose=false,subtitle=false,telop=false,lockMask=false,listRemove=false,childRemove=false,guideShowNamed=false,guideHideNamed=false;
    for(const auto& p:named){infoLog=infoLog||p.rva==InfoAddRva;alloc1=alloc1||p.rva==TimerAlloc1;purpose=purpose||p.rva==TimerPurpose;subtitle=subtitle||p.rva==SubtitleRva;
        telop=telop||p.rva==TelopRva;lockMask=lockMask||p.rva==LockMaskRva;listRemove=listRemove||p.rva==TimerListRemove;childRemove=childRemove||p.rva==RemoveChildRva;guideShowNamed=guideShowNamed||p.rva==GuideShowRva;guideHideNamed=guideHideNamed||p.rva==GuideHideRva;}
    CHECK(infoLog&&alloc1&&purpose&&subtitle&&telop&&lockMask&&listRemove&&childRemove&&guideShowNamed&&guideHideNamed);
    CHECK(mod::uinative::checkPinList(img->sampler,img->sampler.base,named).empty());
    for(const auto* p:absent){
        CHECK(mod::uinative::checkPinList(img->sampler,img->sampler.base,{*p}).empty());   // left out on that build
        Rig r;
        for(size_t i=0;i<p->bytes.size();++i)r.w.put<uint8_t>(Image+p->rva+i,p->bytes[i]<0?uint8_t(0x5a):uint8_t(p->bytes[i]));
        CHECK(mod::uinative::checkPinList(r.s,Image,{*p}).empty());                        // the pinned build has them
        r.w.put<uint8_t>(Image+p->rva,0x00);CHECK(!mod::uinative::checkPinList(r.s,Image,{*p}).empty());}
    // Each named pin's bytes matter on the Xbox build.
    for(const auto& p:named){
        const auto at=img->build(p.rva);const auto keep=img->mem[at];img->mem[at]^=0x55;
        CHECK(!mod::uinative::checkPinList(img->sampler,img->sampler.base,{p}).empty());
        img->mem[at]=keep;}
}
static void testGuideImage(){
    GuideSpec g;g.function=0x27;g.style=1;g.seconds=12;g.text="Hold to agree";
    const uint64_t at=0x50000000ULL;const auto b=guideImage(at,Image,g);
    auto q=[&](size_t o){uint64_t v;std::memcpy(&v,b.data()+o,8);return v;};auto d=[&](size_t o){uint32_t v;std::memcpy(&v,b.data()+o,4);return v;};
    CHECK(b.size()==BytesAt+g.text.size());
    CHECK(q(GroupAt)==Image+GroupVtable&&q(ItemAt)==Image+ItemVtable&&q(TextAt)==Image+TextVtable);
    CHECK(d(GroupAt+0x18)&&d(ItemAt+0x18)&&d(TextAt+0x18));                       // never released to zero
    CHECK(d(GroupAt+0x20)==1&&q(GroupAt+0x28)==at+ArrayAt&&q(ArrayAt)==at+ItemAt);   // Items: one item
    float disp;std::memcpy(&disp,b.data()+GroupAt+0x34,4);CHECK(disp==12.f);
    CHECK(d(GroupAt+0x3c)==PriorityCommon);
    CHECK(d(ItemAt+0x20)==0x27&&d(ItemAt+0x24)==1&&d(ItemAt+0x28)==0xffffffffu&&q(ItemAt+0x30)==at+TextAt);
    uint16_t len;std::memcpy(&len,b.data()+TextAt+0x28,2);CHECK(len==g.text.size());
    CHECK(q(TextAt+0x20)==at+BytesAt&&std::memcmp(b.data()+BytesAt,g.text.data(),g.text.size())==0);
    Rig r;const auto out=r.say("uiprobe guide show 0x27 1 12 Hold to agree",r.frame());
    CHECK(r.guideShows==1&&r.lab.guides()==1&&has(out,"UIPROBE guide shown"));
    CHECK(r.w.get<uint64_t>(0x30000000ULL+ItemAt+0x30)==0x30000000ULL+TextAt);
    CHECK(has(r.say("uiprobe guide show 0x27 1 12",r.frame(0,7,false)),"not in the world"));
}
static void testStringsAndTracker(){
    Rig r;r.w.ustring(0x22000000ULL,0x22001000ULL,u"Order No.1");
    CHECK(uiString(r.s,0x22000000ULL)==std::u16string(u"Order No.1"));
    r.w.put<uint64_t>(0x22002000ULL,0);CHECK(uiString(r.s,0x22002000ULL)==std::u16string());
    r.w.put<uint64_t>(0x22003000ULL,0x22004000ULL);r.w.put<int32_t>(0x22004008ULL,99999);CHECK(!uiString(r.s,0x22003000ULL));
    // The chain: manager -> player 0 -> view -> HUD menu -> logic array holding the tracker.
    const uint64_t M=0x23000000ULL,P=0x23001000ULL,V=0x23002000ULL,H=0x23003000ULL,A=0x23004000ULL,L=0x24000000ULL,Other=0x23005000ULL;
    std::string why;CHECK(!hudLogic(r.s,Image,TrackerVtable,why)&&!why.empty());
    r.w.put<uint64_t>(Image+PlayerManager,M);r.w.put<int32_t>(M+ManagerCount,1);r.w.put<uint64_t>(M+ManagerList,M+0x800);r.w.put<uint64_t>(M+0x800,P);
    r.w.put<uint32_t>(P+PlayerNumber,0);r.w.put<uint64_t>(P+PlayerView,V);r.w.put<uint64_t>(V+ViewHud,H);
    r.w.put<int32_t>(H+HudLogicCount,2);r.w.put<uint64_t>(H+HudLogics,A);r.w.put<uint64_t>(A,Other);r.w.put<uint64_t>(A+8,L);
    r.w.put<uint64_t>(Other,Image+0x1234);r.w.put<uint64_t>(L,Image+TrackerVtable);r.w.put<int32_t>(L+TrackerState,3);
    CHECK(hudLogic(r.s,Image,TrackerVtable,why)==L);
    // To-do 0 of mission 1: a HUDText with a text; its background is not a HUDText.
    const uint64_t El=0x25000000ULL,Bg=0x25001000ULL;
    r.w.put<uint64_t>(todoElement(L,1,0,false),El);r.w.put<uint64_t>(El,Image+HudTextVtable);r.w.ustring(El+TextString,0x25002000ULL,u"Deliver cargo");
    r.w.put<uint64_t>(todoElement(L,1,0,true),Bg);r.w.put<uint64_t>(Bg,Image+0x999);
    int32_t st=-1;const auto lines=trackerLines(r.s,Image,L,st);CHECK(st==3);
    bool text=false,notText=false;for(const auto& t:lines){if(t.where=="m1.t0"&&t.text=="Deliver cargo")text=true;if(t.where=="m1.t0_bg"&&t.text=="(not HUDText)")notText=true;}
    CHECK(text&&notText);
    // set refuses while the background is not a HUDText, then writes both.
    const int before=r.texts;auto out=r.say("uiprobe tracker set 1 0 Cases: you 2",r.frame());
    CHECK(r.texts==before&&has(out,"is not a HUDText"));
    r.w.put<uint64_t>(Bg,Image+HudTextVtable);out=r.say("uiprobe tracker set 1 0 Cases: you 2",r.frame());
    CHECK(r.texts==before+2&&has(out,"now=\"Cases: you 2\""));
    // watch: a change of a line is logged once.
    r.say("uiprobe tracker watch 10",r.frame(0));
    CHECK(r.lab.frame(r.frame(1)).empty());
    r.w.ustring(El+TextString,0x25003000ULL,u"Changed");
    out=r.lab.frame(r.frame(2));CHECK(has(out,"tracker changed")&&has(out,"text=\"Changed\""));
    CHECK(r.lab.frame(r.frame(3)).empty());
    CHECK(has(r.lab.frame(r.frame(11)),"watch end"));
}
static void testTimer(){
    {Rig r;auto out=r.say("uiprobe timer show 0 30 Finish early: 1/3",r.frame(0));
        CHECK(r.adds==1&&r.shows==1&&r.texts==1&&r.lab.timerEntry()==Entry&&has(out,"listed=1"));
        CHECK(r.w.get<float>(Entry+EntryTotal)==30.f);
        CHECK(has(r.say("uiprobe timer show 0 30",r.frame(0)),"one is running"));
        r.lab.frame(r.frame(10));CHECK(r.w.get<float>(Entry+EntryLeft)==20.f);
        out=r.lab.frame(r.frame(31));CHECK(r.hides==1&&r.removes==1&&r.lab.timerEntry()==0&&has(out,"time up"));}
    // The game removed the entry: no write into it afterwards.
    {Rig r;r.say("uiprobe timer show 1 30",r.frame(0));r.w.put<int32_t>(TimerObj+TimerLists[1],0);
        const int w=r.writes;const auto out=r.lab.frame(r.frame(5));
        CHECK(r.writes==w&&r.lab.timerEntry()==0&&has(out,"timer gone"));}
    // A changed world stops it.
    {Rig r;r.say("uiprobe timer show 0 30",r.frame(0,7));const auto out=r.lab.frame(r.frame(1,8));
        CHECK(r.removes==1&&r.lab.timerEntry()==0&&has(out,"world changed"));}
    // off hides and removes.
    // ui2: the list's reference was the only one and removing it freed the entry under the HUD; the probe holds its own.
    {Rig r;r.say("uiprobe timer show 0 30",r.frame(0));r.say("uiprobe timer off",r.frame(1));CHECK(r.hides==1&&r.removes==1&&r.lab.timerEntry()==0);
        CHECK(r.freed==0&&r.w.get<int32_t>(Entry)==1);}
    // At most MaxTimers entries a process (each kept alive).
    {Rig r;for(size_t i=0;i<MaxTimers;++i){r.say("uiprobe timer show 0 30",r.frame(double(i)));r.say("uiprobe timer off",r.frame(double(i)+0.5));}
        CHECK(r.lab.timersMade()==MaxTimers&&has(r.say("uiprobe timer show 0 30",r.frame(100)),"entries made in this process"));}
    {Rig r;CHECK(timerListed(r.s,TimerObj,Entry)==false);r.w.put<int32_t>(TimerObj+0x40,1);r.w.put<uint64_t>(TimerArr+0x40*8,Entry2);
        CHECK(timerListed(r.s,TimerObj,Entry2));}
}
static void testDataSource(){
    Rig r;const uint64_t ds=0x26000000ULL,top=0x26001000ULL,kid=0x26002000ULL,kid2=0x26003000ULL;
    auto node=[&](uint64_t n,uint32_t h,uint64_t parent,std::vector<uint64_t> kids){
        r.w.put<uint32_t>(n+NodeHash,h);r.w.put<uint64_t>(n+NodeParent,parent);r.w.put<int32_t>(n+NodeCount,int32_t(kids.size()));r.w.put<uint64_t>(n+NodeChildren,n+0x800);
        for(size_t i=0;i<kids.size();++i){r.w.put<uint64_t>(n+0x800+8*i,kids[i]);}
        r.w.put<uint64_t>(n+NodeValue,0);r.w.put<uint8_t>(n+NodeHasValue,0);};
    node(ds+DsRoot,0xffffffffu,0,{top});node(top,TopHash,ds+DsRoot,{kid,kid2});node(kid,0x1111,top,{});node(kid2,0x2222,top,{});
    r.w.put<uint64_t>(ds+DsTop,top);r.w.ustring(kid+NodeValue,0x26004000ULL,u"Order 7");r.w.put<uint8_t>(kid+NodeHasValue,1);
    CHECK(looksLikeDataSource(r.s,ds));
    r.w.put<uint64_t>(0x26005000ULL+DsTop,kid);CHECK(!looksLikeDataSource(r.s,0x26005000ULL));
    const auto lines=dumpTree(r.s,ds,MaxNodes);
    CHECK(has(lines,"value=\"Order 7\"")&&has(lines,"nodes=4")&&has(lines,"truncated=0")&&has(lines,"path=root/47774140/1111"));
    CHECK(has(dumpTree(r.s,ds,2),"truncated=1"));
    // The scan finds the object whose first qword is the vtable, also as the last qword of a region.
    r.w.put<uint64_t>(0x27000000ULL,0);r.w.put<uint64_t>(0x27000038ULL,Image+OrdersVtable);
    Scan sc;sc.start({{0x27000000ULL,0x40}},Image+OrdersVtable);while(sc.step(r.s,16)){}
    CHECK(sc.hits().size()==1&&sc.hits()[0]==0x27000038ULL&&sc.scanned()==0x40);
    Scan un;un.start({{0x28000000ULL,0x1000}},1);while(un.step(r.s,1<<20)){}CHECK(un.unreadable()==0x1000&&un.hits().empty());
}
static void testInput(){
    std::array<uint32_t,InputWords> a{},b{};a[0]=1u<<3;b[0]=1u<<5;b[7]=1u<<19;   // 0xf3 = word 7 bit 19
    const auto d=diffBits(a,b);
    CHECK(d.on.size()==2&&d.on[0]==5&&d.on[1]==0xf3);
    CHECK(d.off.size()==1&&d.off[0]==3);
    Rig r;const uint64_t I=0x29000000ULL;r.w.put<uint64_t>(Hub+HubInput,I);
    for(auto off:{InputHeld,InputPressed,InputReleased})for(size_t k=0;k<InputWords;++k)r.w.put<uint32_t>(I+off+4*k,0);
    CHECK(has(r.say("uiprobe input 5",r.frame(0)),"held=none pressed=none released=none"));
    r.w.put<uint32_t>(I+InputHeld,1u<<0x1e);r.w.put<uint32_t>(I+InputPressed,1u<<0x1e);r.w.put<float>(I+InputHoldSeconds+4*0x1e,0.25f);
    auto out=r.lab.frame(r.frame(1));CHECK(has(out,"held_on=0x1e held_off=none pressed=0x1e released=none")&&has(out,"input hold")&&has(out,"0x1e=0.25"));
    r.w.put<uint32_t>(I+InputPressed,0);
    CHECK(r.lab.frame(r.frame(1.2)).empty());
    r.w.put<uint32_t>(I+InputHeld,0);r.w.put<uint32_t>(I+InputReleased,1u<<0x1e);
    out=r.lab.frame(r.frame(1.3));CHECK(has(out,"held_off=0x1e")&&has(out,"released=0x1e"));
    CHECK(has(r.lab.frame(r.frame(6)),"input end"));
    // The second snapshot and the "any input" bytes.
    const uint64_t I2=0x29100000ULL;r.w.put<uint64_t>(Hub+HubInput2,I2);for(size_t k=0;k<InputWords;++k)r.w.put<uint32_t>(I2+InputHeld+4*k,0);
    r.w.put<uint8_t>(I+InputAnyNow,0);r.w.put<uint8_t>(I+InputAny,0);
    out=r.say("uiprobe input 5",r.frame(10));CHECK(has(out,"any_now=0 any=0 second=0x29100000 second_held=none")&&has(out,"in_world=1"));
    r.w.put<uint8_t>(I+InputAnyNow,1);r.w.put<uint8_t>(I+InputAny,1);r.w.put<uint32_t>(I2+InputHeld+4*3,1u<<(0x75-96));
    out=r.lab.frame(r.frame(10.1));CHECK(has(out,"input any t=10.10 now=1 ever=1")&&has(out,"input second t=10.10 at=0x29100000 held_on=0x75"));
    CHECK(!has(r.lab.frame(r.frame(10.2)),"input second"));
}
static void testHudParse(){
    const auto d=parse("uiprobe hud dump 300 S1","S1");CHECK(d&&d->verb==Verb::Hud&&d->mode==Mode::Dump&&d->max==300);
    CHECK(parse("uiprobe hud dump S1","S1")->max==DefaultHudNodes);
    CHECK(!parse("uiprobe hud dump 0 S1","S1"));
    const auto sh=parse("uiprobe hud show 1 <ds-ficon name=actc_Decide> Agree S1","S1");CHECK(sh&&sh->layer==1&&sh->text==u"<ds-ficon name=actc_Decide> Agree");
    CHECK(!parse("uiprobe hud show 2 S1","S1"));
    CHECK(parse("uiprobe hud text "+std::string(600,'x')+" S1","S1"));   // a long wrapped paragraph
    CHECK(!parse("uiprobe hud text S1","S1"));
    CHECK(parse("uiprobe hud count 5 S1","S1")->mode==Mode::Count);
    CHECK(parse("uiprobe hud life 30 S1","S1")->mode==Mode::Watch);
    const auto dl=parse("uiprobe dialog open 0 7 Pick one S1","S1");CHECK(dl&&dl->verb==Verb::Dialog&&!dl->pause&&dl->rows==7&&dl->text==u"Pick one");
    CHECK(!parse("uiprobe dialog open 2 3 S1","S1"));
    CHECK(!parse("uiprobe dialog open 1 8 S1","S1"));
    const auto lk=parse("uiprobe lock dpad 10 S1","S1");CHECK(lk&&lk->verb==Verb::Lock&&!lk->all&&lk->seconds==10);
    CHECK(!parse("uiprobe lock some 10 S1","S1"));
    CHECK(parse("uiprobe bridge on S1","S1")->mode==Mode::Show);
    CHECK(parse("uiprobe pause S1","S1")->verb==Verb::Pause&&parse("uiprobe pausemenu S1","S1")->verb==Verb::PauseMenu);
    const auto ln=parse("uiprobe lock none 5 S1","S1");CHECK(ln&&ln->control&&!ln->all);
    const auto fd=parse("uiprobe hud fields 0x12345678 S1","S1");CHECK(fd&&fd->mode==Mode::Fields&&fd->address==0x12345678);
    CHECK(parse("uiprobe hud fields S1","S1")->address==0&&!parse("uiprobe hud fields 5 S1","S1"));
    const auto st=parse("uiprobe hud set clone pos=10,-20.5 fade=1 units=0,0,1,1 S1","S1");
    CHECK(st&&st->mode==Mode::Tune&&st->clone&&st->tweaks.size()==3&&st->tweaks[0].key=="pos"&&st->tweaks[0].v[1]==-20.5f&&st->tweaks[2].n==4);
    CHECK(!parse("uiprobe hud set pos=1 S1","S1")&&!parse("uiprobe hud set colour=1 S1","S1")&&!parse("uiprobe hud set fade=x S1","S1")&&!parse("uiprobe hud set S1","S1"));
    CHECK(!parse("uiprobe hud set clone S1","S1")&&!parse("uiprobe hud set fade=1e9 S1","S1"));
    const auto cl=parse("uiprobe hud clone infolog Hi there S1","S1");CHECK(cl&&cl->mode==Mode::Clone&&cl->parent==1&&!cl->all&&cl->text==u"Hi there");
    CHECK(parse("uiprobe hud clone off S1","S1")->all&&!parse("uiprobe hud clone left S1","S1"));
    {const auto on=parse("uiprobe hud boxed on S1","S1"),off=parse("uiprobe hud boxed off S1","S1");
     CHECK(on&&on->mode==Mode::Boxed&&on->all&&off&&off->mode==Mode::Boxed&&!off->all&&!parse("uiprobe hud boxed maybe S1","S1"));}
}
static void testHudTree(){
    Rig r;const uint64_t H=0x36000000ULL,A=0x36100000ULL,B=0x36101000ULL,C=0x36102000ULL,Res=0x36103000ULL;
    r.w.put<int32_t>(H+CanvasRoots,1);r.w.put<uint64_t>(H+CanvasRoots+8,H+0x900);r.w.put<uint64_t>(H+0x900,A);
    r.w.put<int32_t>(H+CanvasRoots+LayerStride,0);r.w.put<uint64_t>(H+CanvasRoots+LayerStride+8,0);r.w.put<int32_t>(H+CanvasTexts,4);
    auto el=[&](uint64_t e,uint64_t vt,std::vector<uint64_t> kids){r.w.put<uint64_t>(e,Image+vt);r.w.put<int32_t>(e+ElChildCount,int32_t(kids.size()));r.w.put<uint64_t>(e+ElChildren,e+0x800);
        for(size_t i=0;i<kids.size();++i)r.w.put<uint64_t>(e+0x800+8*i,kids[i]);
        r.w.put<uint64_t>(e+ElResource,0);r.w.put<uint8_t>(e+ElVisible,1);r.w.put<uint8_t>(e+ElAncestorsVisible,1);};
    el(A,VtHudLayer,{B,C});el(B,HudTextVtable,{});el(C,VtHudImage,{A});   // C lists A again: a cycle
    r.w.put<uint64_t>(B+ElResource,Res);r.w.put<uint64_t>(Res+ResName,Res+0x100);const char nm[]="InfoLogTemplate";for(size_t i=0;i<sizeof nm;++i)r.w.put<char>(Res+0x100+i,nm[i]);
    r.w.ustring(B+TextString,0x36104000ULL,u"Hello");
    const auto lines=hudTree(r.s,Image,H,DefaultHudNodes,"test");
    CHECK(has(lines,"roots0=1 roots1=0 texts=4")&&has(lines,"cls=HUDLayer")&&has(lines,"cls=HUDText")&&has(lines,"name=\"InfoLogTemplate\"")&&has(lines,"text=\"Hello\""));
    CHECK(has(lines,"nodes=3 repeats=1 truncated=0"));
    CHECK(has(hudTree(r.s,Image,H,2,"test"),"truncated=1"));
    CHECK(rootListed(r.s,H,0,A)&&!rootListed(r.s,H,1,A)&&!rootListed(r.s,H,0,B));
    const auto ws=textResourceWrites(30);bool font=false,refs=false;
    for(const auto& w:ws){if(w.offset==TrFontSize){int32_t v;std::memcpy(&v,w.bytes.data(),4);font=v==30;}if(w.offset==TrRefs){uint32_t v;std::memcpy(&v,w.bytes.data(),4);refs=v>=RefCount;}}
    CHECK(font&&refs);
}
static void testHud(){
    Rig r;const uint64_t H=0x37000000ULL,H2=0x37100000ULL,L=0x37200000ULL,Res=0x37201000ULL,Stock=0x37202000ULL;
    r.player(H);for(uint64_t h:{H,H2})for(int l=0;l<Layers;++l){r.w.put<int32_t>(h+CanvasRoots+LayerStride*uint64_t(l),0);r.w.put<uint64_t>(h+CanvasRoots+LayerStride*uint64_t(l)+8,0);}
    r.w.put<uint64_t>(L+LogicCanvas,H);r.w.put<uint64_t>(L+LogicResource,Res);r.w.put<uint64_t>(Res+InfoLogTextElement,Stock);
    r.w.put<uint64_t>(Stock,Image+TextResVtable);r.w.put<int32_t>(Stock+TrFontSize,30);
    Hud& h=r.lab.hud();
    CHECK(has(r.say("uiprobe hud state",r.frame(0)),"hooked=0")&&r.hooks==0);
    CHECK(has(r.say("uiprobe hud text x",r.frame(0)),"nothing shown"));
    CHECK(has(r.say("uiprobe hud show 0 Hello",r.frame(0)),"hook in")&&r.hooks==1);
    h.hook(r.s,Image,L,10,7);auto out=r.lab.frame(r.frame(0.1));
    CHECK(has(out,"hook first call thread=7")&&has(out,"hud created")&&has(out,"listed=1")&&has(out,"text set")&&r.made==1&&r.roots==1);
    const uint64_t el=h.element();CHECK(el&&rootListed(r.s,H,0,el));
    CHECK(r.w.get<float>(el+ElFade)==1.f&&has(out,"vis=1/1 fade=1.00"));   // ui1: a root whose fade stayed 0 is never drawn
    h.hook(r.s,Image,L,10.1,7);CHECK(r.made==1&&r.texts==1);
    r.say("uiprobe hud text <color name=cyan>Hi</color>",r.frame(0.2));h.hook(r.s,Image,L,10.2,7);
    CHECK(has(r.lab.frame(r.frame(0.3)),"now=\"<color name=cyan>Hi</color>\""));
    // Layer 1 (PostMenu): taken out of layer 0, added to layer 1.
    r.say("uiprobe hud show 1",r.frame(0.4));h.hook(r.s,Image,L,10.4,7);
    CHECK(r.unroots==1&&rootListed(r.s,H,1,el)&&!rootListed(r.s,H,0,el)&&h.element()==el);
    // Count: the text each second of the hook's clock.
    r.say("uiprobe hud count 5",r.frame(0.5));h.hook(r.s,Image,L,100,7);h.hook(r.s,Image,L,102.5,7);
    out=r.lab.frame(r.frame(0.6));CHECK(has(out,"OpenStrand test 0")&&has(out,"OpenStrand test 2"));
    // A new canvas: the old element is dropped without a call, a new one is made there.
    const int unroots=r.unroots;r.w.put<uint64_t>(L+LogicCanvas,H2);h.hook(r.s,Image,L,103,7);
    out=r.lab.frame(r.frame(0.7));CHECK(has(out,"canvas changed")&&r.unroots==unroots&&r.made==2&&rootListed(r.s,H2,1,h.element()));
    // The game took it out of the list: dropped, made again.
    r.w.put<int32_t>(H2+CanvasRoots+LayerStride,0);h.hook(r.s,Image,L,104,7);
    out=r.lab.frame(r.frame(0.8));CHECK(has(out,"element gone")&&r.made==3);
    // off: hidden and out of its list.
    const uint64_t last=h.element();r.say("uiprobe hud off",r.frame(0.9));h.hook(r.s,Image,L,105,7);
    CHECK(r.w.get<uint8_t>(last+ElVisible)==0&&!rootListed(r.s,H2,1,last)&&h.element()==0);
    // dump from the hook, then from the tick when the hook does not run.
    r.say("uiprobe hud dump",r.frame(1));h.hook(r.s,Image,L,106,7);CHECK(has(r.lab.frame(r.frame(1.1)),"hud tree from=hook"));
    r.say("uiprobe hud dump",r.frame(2));out=r.lab.frame(r.frame(2.5));CHECK(!has(out,"hud tree")&&has(out,"hook idle"));
    out=r.lab.frame(r.frame(4.1));CHECK(has(out,"hud tree from=tick canvas=0x37000000"));
    h.hook(r.s,Image,L,107,7);CHECK(has(r.lab.frame(r.frame(4.2)),"hook running again"));
    // life: the canvas the game thread reads, one line per change.
    r.say("uiprobe hud life 10",r.frame(5));r.player(H2);
    out=r.lab.frame(r.frame(5.5));CHECK(has(out,"hud life t=5.50 canvas old=0x37000000 new=0x37100000"));
    CHECK(!has(r.lab.frame(r.frame(6)),"hud life t="));
    // A stock that is not a HUDTextResource: nothing is made.
    Rig q;q.player(H);q.w.put<uint64_t>(L+LogicCanvas,H);q.w.put<uint64_t>(L+LogicResource,Res);q.w.put<uint64_t>(Res+InfoLogTextElement,Stock);q.w.put<uint64_t>(Stock,Image+0x1234);
    q.say("uiprobe hud show 0",q.frame(0));q.lab.hud().hook(q.s,Image,L,1,7);
    CHECK(q.made==0&&has(q.lab.frame(q.frame(0.1)),"is not a HUDTextResource"));
}
static void testHudFields(){
    // The pure parts: a tweak's writes, the diff, the first drawn HUDText, a child's index.
    Tweak t;t.key="fade";t.v[0]=1;t.n=1;const auto fw=tweakWrites(t);
    CHECK(fw.size()==2&&fw[0].offset==ElFade&&fw[1].offset==ElFadeRate);
    t.key="pos";CHECK(tweakWrites(t).empty());
    const Fields a{{"vis","1"},{"fade","0.00"},{"text","\"a\""}},b{{"vis","1"},{"fade","1.00"},{"text","\"b\""}};
    const auto d=fieldDiff("ours",a,"stock",b);CHECK(d.size()==1&&d[0]=="UIPROBE hud fields diff fade ours=0.00 stock=1.00");
    Rig r;const uint64_t H=0x39000000ULL,Root=0x39100000ULL,Hidden=0x39101000ULL,Shown=0x39102000ULL,L=0x39200000ULL,Res=0x39201000ULL,Stock=0x39202000ULL,Slot=0x39203000ULL,Box=0x39204000ULL;
    r.player(H);for(int l=0;l<Layers;++l){r.w.put<int32_t>(H+CanvasRoots+LayerStride*uint64_t(l),0);r.w.put<uint64_t>(H+CanvasRoots+LayerStride*uint64_t(l)+8,0);}
    r.w.put<int32_t>(H+CanvasRoots,1);r.w.put<uint64_t>(H+CanvasRoots+8,H+0x900);r.w.put<uint64_t>(H+0x900,Root);
    auto el=[&](uint64_t e,uint64_t vt,uint8_t vis,float fade,std::vector<uint64_t> kids,uint64_t parent){r.w.put<uint64_t>(e,Image+vt);r.w.put<int32_t>(e+ElChildCount,int32_t(kids.size()));r.w.put<uint64_t>(e+ElChildren,e+0x800);
        for(size_t i=0;i<kids.size();++i)r.w.put<uint64_t>(e+0x800+8*i,kids[i]);
        r.w.put<uint64_t>(e+ElResource,0);r.w.put<uint8_t>(e+ElVisible,vis);r.w.put<uint8_t>(e+ElAncestorsVisible,1);r.w.put<float>(e+ElAlpha,1.f);r.w.put<float>(e+ElFade,fade);r.w.put<float>(e+ElOpacity,1.f);
        r.w.put<uint64_t>(e+ElParent,parent);r.w.put<uint64_t>(e+ElCanvas,H);};
    el(Root,VtHudElement,1,0.f,{Hidden,Shown},0);el(Hidden,HudTextVtable,0,1.f,{},Root);el(Shown,HudTextVtable,1,1.f,{},Root);
    r.w.ustring(Hidden+TextString,0x39300000ULL,u"hidden");r.w.ustring(Shown+TextString,0x39301000ULL,u"shown");
    CHECK(drawnText(r.s,Image,H,{})==Shown&&drawnText(r.s,Image,H,{Shown})==0);
    CHECK(childIndex(r.s,Root,Shown)==1&&childIndex(r.s,Root,Root)==-1);
    const auto sf=elementFields(r.s,Image,H,Shown);
    auto field=[&](const Fields& f,const std::string& k){for(const auto& [kk,v]:f)if(kk==k)return v;return std::string("(none)");};
    CHECK(field(sf,"root")=="L0#0"&&field(sf,"depth")=="1"&&field(sf,"chain_visible")=="1"&&field(sf,"drawn_alpha")=="1.00"&&field(sf,"text")=="\"shown\"");
    // The hook: ours (a draw root) and a clone under the layer-0 root; fields of both next to the drawn stock text; set.
    r.w.put<uint64_t>(L+LogicCanvas,H);r.w.put<uint64_t>(L+LogicResource,Res);r.w.put<uint64_t>(Res+InfoLogTextElement,Stock);
    r.w.put<uint64_t>(Stock,Image+TextResVtable);r.w.put<int32_t>(Stock+TrFontSize,30);
    r.w.put<uint64_t>(L+InfoLogSlot0,Slot);r.w.put<uint64_t>(Slot+ElParent,Box);el(Box,VtHudElement,1,1.f,{},0);
    Hud& h=r.lab.hud();
    CHECK(has(r.say("uiprobe hud clone root Cloned",r.frame(0,7,false)),"not in the world"));
    r.say("uiprobe hud show 0 Mine",r.frame(0));r.say("uiprobe hud clone root Cloned",r.frame(0));h.hook(r.s,Image,L,1,7);
    auto out=r.lab.frame(r.frame(0.1));const uint64_t c=h.clone();
    CHECK(c&&has(out,"hud clone made")&&has(out,"index=2")&&has(out,"clone text set")&&r.w.get<uint64_t>(c+ElParent)==Root&&r.w.get<float>(c+ElFade)==1.f);
    CHECK(has(r.say("uiprobe hud clone infolog",r.frame(0.2)),"clone off first"));
    r.say("uiprobe hud set clone pos=12,34 fade=0.5",r.frame(0.3));r.say("uiprobe hud set size=800,100 opacity=0.25",r.frame(0.3));h.hook(r.s,Image,L,2,7);
    out=r.lab.frame(r.frame(0.4));const uint64_t mine=h.element();
    CHECK(r.w.get<float>(c+ElPosition)==12.f&&r.w.get<float>(c+ElPosition+4)==34.f&&r.w.get<float>(c+ElFade)==0.5f&&r.w.get<float>(mine+ElSize)==800.f&&r.w.get<float>(mine+ElOpacity)==0.25f);
    CHECK(has(out,"hud set clone el=")&&has(out,"hud set ours el="));
    r.say("uiprobe hud fields",r.frame(0.5));h.hook(r.s,Image,L,3,7);out=r.lab.frame(r.frame(0.6));
    CHECK(has(out,"who=ours at="+std::string("0x")+[&]{char b[20];std::snprintf(b,sizeof b,"%llx",(unsigned long long)mine);return std::string(b);}())&&has(out,"who=stock at=0x39102000")&&
          has(out,"diff opacity ours=0.25 stock=1.00")&&has(out,"diff fade clone=0.50 stock=1.00")&&has(out,"diff root ours=L0#1 stock=L0#0")&&has(out,"fields end"));
    // clone off: hidden, out of its parent; a clone the game took out is dropped untouched.
    r.say("uiprobe hud clone off",r.frame(1));h.hook(r.s,Image,L,4,7);out=r.lab.frame(r.frame(1.1));
    CHECK(r.childRemoves==1&&childIndex(r.s,Root,c)<0&&h.clone()==0&&has(out,"still_child=0"));
    r.say("uiprobe hud clone infolog Info",r.frame(2));h.hook(r.s,Image,L,5,7);const uint64_t c2=h.clone();
    CHECK(c2&&r.w.get<uint64_t>(c2+ElParent)==Box);
    r.w.put<int32_t>(Box+ElChildCount,0);h.hook(r.s,Image,L,6,7);out=r.lab.frame(r.frame(2.1));
    CHECK(has(out,"clone gone")&&h.clone()&&h.clone()!=c2&&r.childRemoves==1);   // still wanted: made again
    r.say("uiprobe hud set clone fade=1",r.frame(3));
    r.say("uiprobe hud clone off",r.frame(3));h.hook(r.s,Image,L,7,7);CHECK(has(r.lab.frame(r.frame(3.1)),"no element (clone)"));
}
static void testMenus(){
    {Dialog d;CHECK(!d.decided(2));d.want({u"Row 1",u"Row 2",u"Row 3",u"Row 4",u"Row 5"});
        CHECK(d.extraRows(0x10).size()==2&&d.extraRows(0x10).empty());
        CHECK(d.decided(4)&&d.chosen()==4&&has(d.drain(),"label=\"Row 5\""));
        d.clear();CHECK(!d.ours()&&!d.decided(1));}
    const auto all=lockMask(true),dpad=lockMask(false);int na=0,nd=0;for(auto v:all)for(int k=0;k<32;++k)na+=(v>>k)&1;for(auto v:dpad)for(int k=0;k<32;++k)nd+=(v>>k)&1;
    CHECK(na==int(InputFunctions)&&nd==8&&(dpad[0]&(1u<<0x1e))&&(dpad[3]&(1u<<(0x75-96))));
    const uint64_t H=0x38000000ULL,PC=0x35000000ULL,GS=0x38100000ULL,GM=0x38101000ULL;
    Rig r;r.player(H,PC);
    std::string why;CHECK(controller(r.s,Image,why)==PC);
    r.w.put<uint64_t>(Image+GameStateGlobal,GS);r.w.put<uint64_t>(GS+GameStateBits,SystemPauseBit|1);r.w.put<uint64_t>(Image+GameModuleGlobal,GM);r.w.put<int32_t>(GM+PauseCounter,1);r.w.put<float>(GM+TimeScale,0.f);
    auto out=r.say("uiprobe pause",r.frame(0));CHECK(has(out,"system_pause=1")&&has(out,"pause_counter=1 time_scale=0.00")&&has(out,"busy=0"));
    // The dialogue: refused while busy; its slots go back once it has been current and closed.
    r.busyNow=true;CHECK(has(r.say("uiprobe dialog open 0 5",r.frame(0)),"busy"));r.busyNow=false;
    out=r.say("uiprobe dialog open 0 5",r.frame(0));CHECK(has(out,"dialog opened pause=0 rows=5")&&r.lab.active());
    CHECK(has(r.say("uiprobe dialog open 0 5",r.frame(0)),"the probe's is up"));
    r.w.put<uint64_t>(GS+GameStateBits,1);out=r.lab.frame(r.frame(0.5));CHECK(has(out,"dialog current")&&has(out,"dialog pause t=0.50 system_pause=0"));
    CHECK(r.restores==0);
    r.w.put<uint8_t>(DlgObj+DlgUp,0);r.w.put<uint64_t>(Hub+HubMenuPending,0);out=r.lab.frame(r.frame(1));
    CHECK(has(out,"dialog closed why=closed")&&r.restores==1&&!r.lab.active());
    // close: quits the menu.
    r.say("uiprobe dialog open 1 2",r.frame(2));r.say("uiprobe dialog close",r.frame(2.1));CHECK(r.quits==1&&r.w.get<uint8_t>(DlgObj+DlgUp)==0);
    // The pause menu over a busy UI: refused.
    r.w.put<uint64_t>(Hub+HubPauseInfo,PauseInfo);r.busyNow=true;out=r.say("uiprobe pausemenu",r.frame(3));CHECK(r.pauseMenus==1&&has(out,"busy_before=1")&&has(out,"result=refused"));
    r.busyNow=false;r.w.put<uint64_t>(Hub+HubMenuPending,0);CHECK(has(r.say("uiprobe pausemenu",r.frame(3)),"result=opened"));
    // The input lock: on, the position each half second, off at time up.
    out=r.say("uiprobe lock dpad 2",r.frame(10));CHECK(r.locks==1&&has(out,"mode=dpad")&&has(out,"id=0x55495052"));
    out=r.lab.frame(r.frame(10.6));CHECK(has(out,"lock t=10.60 pos=1.00,2.00,3.00"));
    out=r.lab.frame(r.frame(12.1));CHECK(r.unlocks==1&&has(out,"lock off why=time up")&&lockTable(r.s,PC).find("[0 free]")!=std::string::npos);
    r.say("uiprobe lock all 30",r.frame(13));out=r.lab.frame(r.frame(13.1,8));CHECK(r.unlocks==2&&has(out,"world changed"));
    r.say("uiprobe lock all 30",r.frame(14));CHECK(has(r.lab.shutdown(),"why=unload")&&r.unlocks==3);
    // The control run: no lock call, positions and the controller's masks in effect, nothing to remove at the end.
    out=r.say("uiprobe lock none 1",r.frame(15));CHECK(r.locks==3&&has(out,"mode=none")&&has(out,"effect=bitsA="));
    out=r.lab.frame(r.frame(15.6));CHECK(has(out,"lock t=15.60 pos=1.00,2.00,3.00")&&has(out,"effect=bitsA=0 intA=0x0"));
    out=r.lab.frame(r.frame(16.1));CHECK(has(out,"lock off why=time up mode=none")&&r.unlocks==3);
    // Bridge Link: forced to Enabled while on, the first value written back on off.
    r.w.put<uint64_t>(Hub+HubTopMenu,Top);r.w.put<uint8_t>(Top+TopMenuBridge,2);
    r.say("uiprobe bridge on",r.frame(20));out=r.lab.frame(r.frame(20.1));CHECK(r.w.get<uint8_t>(Top+TopMenuBridge)==0&&has(out,"status=2 forced=0"));
    r.w.put<uint8_t>(Top+TopMenuBridge,2);r.lab.frame(r.frame(20.2));CHECK(r.w.get<uint8_t>(Top+TopMenuBridge)==0);
    out=r.say("uiprobe bridge off",r.frame(20.3));CHECK(r.w.get<uint8_t>(Top+TopMenuBridge)==2&&has(out,"restored=2"));
}
int main(){
    testParse();testGate();testPins();testXboxPins();testGuideImage();testStringsAndTracker();testTimer();testDataSource();testInput();testHudParse();testHudTree();testHud();testHudFields();testMenus();
    if(failures){std::fprintf(stderr,"uiprobe: %d failure(s)\n",failures);return 1;}
    std::puts("uiprobe test passed");return 0;}
