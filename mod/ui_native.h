#pragma once
// The game's own UI calls and layouts the player build uses (build 13300582; every address is an RVA from the image base):
//   - HUD text (hudtext.h, mod_runtime_hudtext.cpp: the story strip, the group panel, the hand-in and vote cards, the status
//     screen): our own HUDText made with the element factory inside a layer of our own, listed as a top-level draw item,
//     hidden then shown so its fade is 1, its text set through the game's setter, all inside the HUD update, which the
//     info log's pre-update slot taps (hudTapOn);
//   - the common dialogue and the menus (dialog.cpp, storydialog_native.cpp): the hub, the dialogue object and its
//     DataSource tree, the menu calls, the player's input lock.
// Each was proven live with the native-UI lab (uiprobe.h), which builds its lab verbs on this file and is not part of the
// player build. Pure but for calls(), hudTapOn/labTapOn/shutdown (Windows): the readers run on a Sampler.
#include "codepins.h"
#include "gamelayout.h"
#include "discovery.h"
#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::uinative {
// ---- The UI hub, strings, the common dialogue and the menus ----
constexpr uint64_t HubGlobal=game::UIHub::Slot;
constexpr uint64_t MakeStringRva=0x191ca20,ReleaseRva=0x191cad0;
// DataSource string tree (node 0x38 bytes: +0 u32 hash, +8 parent, +0x10 int count, +0x18 Node** children, +0x20 u32,
// +0x28 UI string, +0x30 bool has value).
constexpr uint64_t NodeHash=0x00,NodeParent=0x08,NodeCount=0x10,NodeChildren=0x18,NodeCache=0x20,NodeValue=0x28,NodeHasValue=0x30;
// Pause, menus and the common dialogue (the menus/input study).
constexpr uint64_t GameStateGlobal=game::DSGameState::Slot,GameStateBits=game::DSGameState::Bits,
    GameModuleGlobal=game::GameModule::Slot,PauseCounter=game::GameModule::PauseCounter,TimeScale=game::GameModule::TimeScale;constexpr uint64_t SystemPauseBit=1ull<<28;
constexpr uint64_t HubMenuCurrent=0x390,HubMenuPending=0x398,HubDialog=0x2c0,HubPauseInfo=0x2a0,HubTopMenu=0x180,TopMenuBridge=0x29,MenuGlobal=game::Menu::Slot;
constexpr uint64_t DlgUp=0x20,DlgRecord=0x30,DlgWaiting=0x78,DlgAnswer=0x88;
constexpr uint64_t OpenPageRva=0x300d700,MenuResourceRva=0x3006410,PageDialog=0x218,FactOpened=0x3c8,CopyRecordRva=0x30dcaa0,FactContextRva=0x1b0a700,SetFactRva=0x2992f30;
constexpr uint64_t BusyRva=0x3007d70,FillRecordRva=0x30e7c10,EmptyStringRva=0x191caa0,AssignRva=0x191caf0,AssignCharsRva=0x191cbc0,PauseOpenRva=0x3235df0,QuitMenuRva=0x1b1eb60;
constexpr uint64_t DecideSlot=0x4d0bb18,DecideThunk=0x30d57b0,FnSelectView=0xa8,FocusedRva=0x1b46cf0;
constexpr uint64_t DialogDsVtable=0x3e67b88,DsFillSlot=0x28,DsFillRva=0x30e4780,DsTree=0x20,DsRootNode=0x28,DsChanged=0x60,ChildRva=0x1b257d0;
constexpr uint64_t NodeBool=0x20;constexpr uint32_t HashSlctItem=0x6c503fb2,HashIsVisible=0x27e7c41d,HashItemText=0x4b9927d9,MaxDialogRows=7;
// Player input locks.
constexpr uint64_t PlayerLink=0x70,LinkController=0x330,ControllerBack=0x20,LockSlots=0x4f88,LockStride=0x68,LockInUse=0x65,LockIntA=0x30;constexpr int LockCount=8;
constexpr uint64_t LockAllRva=0x26ba720,LockMaskRva=0x26ba330,UnlockRva=0x26b6010;constexpr uint32_t LockId=0x55495052;   // 'UIPR'

// ---- The HUD canvas H and its elements ----
constexpr uint64_t CanvasRoot=0x198,CanvasRoots=0x1e58,LayerStride=0x10,CanvasTexts=0x1f20;constexpr int Layers=2;
constexpr uint64_t ElSize=0x20,ElResource=0x28,ElCanvas=0x30,ElChildCount=0x40,ElChildren=0x48,ElVisible=0x70,ElAncestorsVisible=0x71,ElAlpha=0x8c,ElFade=0xa8,ElPosition=0xf0;
constexpr uint64_t HudTextVtable=0x3f1bc10,SetTextRva=0x3646c40,SizeSlot=0x30;
constexpr uint32_t RefCount=0x10000;   // RTTIRefObject +0x18 (the game masks 0x3fffff): never reaches zero
constexpr uint64_t ObjRefs=0x18;       // that count, in any RTTIRefObject (a typeface the text borrows)
// The tap: the info-log logic's pre-update slot (DSUIHUDLogicBase handler 0x303dad0 calls vtbl+0x48 every update).
constexpr uint64_t InfoLogVtable=0x3e50228,PreUpdateSlot=0x48,PreUpdateOriginal=0x18e9b10,LogicResource=0x08,LogicCanvas=0x18,InfoLogTextElement=0xc0;
constexpr uint64_t InfoLogUpdateSlot=0x58,InfoLogUpdate=0x307a920;   // the info log's update: names the vtable as the expected one
// The mod's text resource (HUDTextResource, 0x100) and the calls that make it an element on screen.
constexpr uint64_t TextResVtable=0x3f1a740,TextResCtorRva=0x3638ca0,StringCopyRva=0x190adf0,FactoryRva=0x364f400,AddRootRva=0x36fc1b0,RemoveRootRva=0x3700820,ShowElementRva=0x37028c0;
constexpr size_t TextResSize=0x100;
constexpr uint64_t LayerResCtorRva=0x3636780,LrChildren=0x68;constexpr size_t LayerResSize=0xc0;constexpr float CanvasWidth=1920.f,CanvasHeight=1080.f;
constexpr uint64_t TrRefs=0x18,TrSnap=0x28,TrPosition=0x40,TrSize=0x50,TrColor=0x80,TrTypeface=0xc0,TrStyle=0xc8,TrFontSize=0xd0,TrMode=0xe8,TrAlign=0xf8;
constexpr size_t MaxHudNodes=5000,DefaultHudNodes=1500,MaxHudDepth=32,MaxHudElements=64;

// The first bytes of every function the player build calls here (-1: any byte, a rip displacement), and where the Xbox app's
// build (docs/design/xbox.md) compiled it to other bytes, its own ({"xbox",{...}}). A pin with {"xbox",{}} is code that build
// does not have as a function (inlined into its callers): checkPinList leaves it out there and the code that needs it
// there does the same work another way (xboxBuild below).
using Pin=codepins::Pin;
const std::vector<Pin>& playerPins();
// "" or the first pin of `list` whose bytes differ (or cannot be read) in the running build; a pin that build has no code for
// by design is not checked there.
std::string checkPinList(const discovery::Sampler&,mod::ImageBase base,const std::vector<Pin>& list);
// The Xbox app's build (codepins::buildName). What its game code does differently, found by reading both builds:
//  - the HUD's draw-root add and remove are virtual functions 10 and 11 of HUDLayer there (the pinned build's are tail calls into
//    helpers 0x36fc1b0 and 0x3700820 taking the canvas and the layer index): the same functions run on a stand-in layer object
//    that holds only the two fields they read, +0x28 (the layer's resource, its index at +0xb0) and +0x30 (the canvas);
//  - the dialogue box: the OnDecide method slot and the empty-string helper (a plain string of no characters is the same).
// Places only that build has (image.h BuildOnly: offsets in its own image), with the bytes they must have.
constexpr image::BuildOnly XboxLayerAdd={"xbox",0x325df70};
constexpr image::BuildOnly XboxLayerRemove={"xbox",0x325dff0};
constexpr image::BuildOnly XboxDecideSlot={"xbox",0x4af9018};
constexpr uint64_t XboxLayerResource=0x28,XboxLayerCanvas=0x30,XboxLayerIndex=0xb0;
// The stand-in layer object those functions run on: its fields at the offsets above, nothing else.
struct XboxLayer {
    alignas(16) uint8_t head[XboxLayerResource]{};uint64_t resource=0,canvas=0;
    alignas(16) uint8_t resourceBody[XboxLayerIndex+8]{};
    XboxLayer(uint64_t H,int layer);
    XboxLayer(const XboxLayer&)=delete;XboxLayer& operator=(const XboxLayer&)=delete;
};
const std::vector<codepins::OnlyPin>& xboxPins();
// "" when the running build's HUD layer slots (above) are the expected code; "" also on any other build.
std::string checkXboxPins(const discovery::Sampler&);
bool xboxBuild(const discovery::Sampler&);
// The HUD draw roots: H's list of `layer` gets `el` / loses it, on either build (Windows).
void addRoot(const discovery::Sampler&,uint64_t H,int layer,uint64_t el);
void removeRoot(const discovery::Sampler&,uint64_t H,int layer,uint64_t el);
// A string of no characters in the game's string type at `text` (the pinned build's empty-string helper; on the Xbox build the
// game's own make-from-UTF-16 of an empty string, which hands out the same shared empty string) (Windows).
void emptyText(const discovery::Sampler&,void* text);

// ---- Readers ----
// Player 0's controller (the input lock's owner): *(*(P+0x70)+0x330)-0x20; why says what stopped it.
std::optional<uint64_t> controller(const discovery::Sampler&,mod::ImageBase base,std::string& why);
// Is el in H's draw-root list of layer?
bool rootListed(const discovery::Sampler&,uint64_t H,int layer,uint64_t el);
// The game's own list of the orders under way with their to-dos, top left: it comes up by itself when an order is taken, handed in or changes, and
// goes again. Its state machine is one byte, 0 while it is not on the screen (0x30ad561); the bytes after it are left over from other things.
constexpr uint64_t PlayerManager=game::PlayerManager::Slot,ManagerCount=game::PlayerManager::Count,ManagerList=game::PlayerManager::Players,
    PlayerNumber=game::Player::Number,PlayerView=game::PlayerGame::View,ViewHud=0x610,HudLogicCount=0x1a8,HudLogics=0x1b0;
constexpr uint64_t TrackerVtable=0x3e56d58,TrackerState=0x680;
// Player 0's HUD canvas (view +0x610), and its logic whose vtable is image+vtable; why says what stopped it.
std::optional<uint64_t> canvas(const discovery::Sampler&,mod::ImageBase base,std::string& why);
std::optional<uint64_t> hudLogic(const discovery::Sampler&,mod::ImageBase base,uint64_t vtable,std::string& why);
// Whether it is on the screen now; false when it cannot be read. `at` is the caller's memory of where it is, checked against the HUD of now every time.
struct Tracker {uint64_t logic=0;int32_t index=0;};   // where it is among the HUD's logics
bool trackerShown(const discovery::Sampler&,mod::ImageBase base,Tracker& at);
// The element all of the game's own HUD hangs from (hudcover.h): the canvas's root, else the first of the normal layer; 0 when neither is one.
uint64_t gameRoot(const discovery::Sampler&,uint64_t H);
// A top-level element's layout (0x37036d0) writes an identity transform and ignores position and anchor when it has no
// parent, so makeText wraps its text in a layer of our own (a HUDLayerResource with the text as its one child): the layer
// is the draw root, the text is placed inside it. textOf gives the text of a root made that way (the root itself when it has no child).
uint64_t textOf(const discovery::Sampler&,uint64_t root);
// The resource (a HUDTextResource) of the first HUDText in the canvas, hidden or not, whose style name is `style` ("dropshadow" is
// the order tracker's); 0: none. Its typeface and style are what a text of ours borrows to look like that one.
uint64_t textResourceWithStyle(const discovery::Sampler&,mod::ImageBase base,uint64_t H,const std::string& style,std::vector<std::string>* styleNames=nullptr);   // styleNames: every distinct style met
void setBoxedText(bool on);   // lab: false makes the bare parentless text again, to compare

// The bytes written into a constructed HUDTextResource (after the constructor, before the factory).
struct Write {uint64_t offset;std::vector<uint8_t> bytes;};

// ---- The game's HUD text calls (Windows; injected so the tests run game-free) ----
struct Calls {
    std::function<uint64_t(uint64_t H,uint64_t stock,const std::vector<Write>&)> makeText;   // the element (0: none)
    std::function<void(uint64_t H,int layer,uint64_t el)> addRoot,removeRoot;
    std::function<void(uint64_t el,bool shown,float fade)> showElement;
    std::function<void(uint64_t element,const std::u16string& text)> setText;
};
Calls calls(const discovery::Sampler&);   // throws off Windows or when a pin differs

// ---- The HUD update tap ----
// fn(ctx, logic) runs inside every HUD update (the info log's pre-update, logic is its DSUIInfoLogHUDLogic: +0x18 the
// canvas, +0x08 its resource). The slot is put in once, by the first tap; hudTapOff stops the player build's calls,
// labTapOff the lab's (the slot stays until shutdown()). "" or why not.
using HudTap=void(*)(void* ctx,uint64_t logic);
std::string hudTapOn(const discovery::Sampler&,HudTap fn,void* ctx);
void hudTapOff();
std::string labTapOn(const discovery::Sampler&,HudTap fn,void* ctx);   // the native-UI lab's tap, called after the player build's
void labTapOff();
// Puts the slot back and stops both taps (module unload); true when the slot was in (the caller waits a moment: a HUD
// update still inside the tap returns through this module).
bool shutdown();
}
