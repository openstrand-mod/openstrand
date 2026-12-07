#pragma once
// A lab instrument for the game's own UI (research hypotheses H1-H8 of the native-UI study): one verb family that shows
// mod text through native channels the mod does not use yet and reads back what the game did, so one live session can
// answer which channel works. Nothing here is a feature: nothing is called unless a lab command asks. Build 13300582;
// every address is an RVA from the image base.
//
// Lab (puppet_probe and the lab's command files, stamped; refused in a release build). Each line ends with the stamp and
// every answer line starts `UIPROBE `:
//   uiprobe state                     read only: the UI hub *(image+0x7c00128), its data objects used below, the subtitle
//                                     gate (hub +0x3f8 bit 6, +0x420), the telop busy word and the tracker logic.
//   uiprobe caption [TEXT | off]      H1: the common telop (0x3055f40) with TEXT as its body, markup passed through
//                                     (default `A <color name=red>B</color> <color name=green>C</color><br>D`); `\n` is a
//                                     line feed. `off` hides it (0x3054b10).
//   uiprobe info COLOUR|all [TEXT]    H1: one info-log line (0x3084d10) with colour byte COLOUR (0..15); `all` adds one
//                                     line for each of 0..4. The game wraps the text in <color name=...> for 1..4.
//   uiprobe timer show KIND SECONDS [TEXT] | off | dump
//                                     H2: one TimerHUD entry (data object hub+0x70): KIND 0 (allocator 0x30bbc40, list
//                                     T+0x20) or 1 (0x30bbd40, list T+0x30); purpose text set by 0x30ccd70; seconds
//                                     written at +0x14 (total) and +0x10 (left, each tick, as the mission timers do);
//                                     the probe holds a reference of its own (+0 count, as the game's owners do: the list's
//                                     is the only one otherwise, so 0x30c7650 freed the entry at once; ui2 crashed in the
//                                     next HUD frame's allocator); never released, at most MaxTimers a process;
//                                     shown by 0x30cce70(e,1,0). It ends after SECONDS or on `off`: hidden, then removed
//                                     by 0x30d4a40 (0x30c7650 takes it off T's lists and releases it). Each tick the entry
//                                     must still be in one of T's lists, or the mod forgets it without a write.
//   uiprobe guide show FUNCTION STYLE SECONDS [TEXT] | off | dump
//                                     H3: ShowOperationGuide (0x3055140) of a table group resource the mod builds: a fake
//                                     LocalizedTextResource (UTF-8 at +0x20, byte length u16 at +0x28), one table item
//                                     (PrimaryIcon {FUNCTION, STYLE}: EDSFunction 0..0x14a, EDSUIButtonIconStyleType 0..2)
//                                     and the group (Items, DisplaySec SECONDS, priority COMMON). The resources are never
//                                     freed (the HUD keeps the group pointer); at most MaxGuides per process. `off`:
//                                     HideOperationGuide (0x3054ac0) of the last group. `dump`: the guide data object
//                                     (hub+0xa8) +0x30 group, +0x240 shown, +0x122 hide asked, and the input device.
//   uiprobe tracker read | watch SECONDS | set I J TEXT
//                                     H4: the mission telop logic (DSUIMissionTelopHUDLogic, vtable 0x3e56d58) found in
//                                     player 0's HUD menu (manager 0x7bc7568, player +0xd0, view +0x610, logic array
//                                     +0x1b0 count +0x1a8): its state (+0x680) and the text of every HUDText element it
//                                     holds (string at element +0x150). `watch`: those lines each time they change.
//                                     `set`: to-do J of mission I (0..2) and its background get TEXT through the set-text
//                                     function 0x3646c40, from the game thread (the HUD job may be drawing: lab risk).
//   uiprobe ds find [VTABLE] | dump [ADDR] [MAX]
//                                     H5: a read-only scan of the process's committed private read-write memory for
//                                     objects whose first qword is image+VTABLE (default 0x3e82998, the Orders page's
//                                     DSUIDeviceMissionMenuDataSource), ScanBytesPerTick a tick; each hit is checked as a
//                                     DataSource (its +0x90 node has hash 0x47774140 and +0x28 as parent). `dump`: the
//                                     string tree from ADDR (default the last checked hit) +0x28, depth first, MAX nodes.
//   uiprobe subtitle [SECONDS] [TEXT] H6: ShowPrototypeSubtitle (0x30551a0, const char16_t*, float) and the gate it reads.
//   uiprobe input SECONDS | off       H8, corrected by the menus/input study (L1): the UI pad snapshot *(hub+0x340), bit f =
//                                     EDSFunction f in u32[11] sets: held (+0x1750), pressed this frame (+0x177c, what
//                                     IsFunctionPressed 0x3054bf0 reads), released this frame (+0x17a8), and seconds held
//                                     (float[331] at +0x1858). One line when the held set changes or an edge is seen, and
//                                     the seconds of every held function each half second. Also watched: the second
//                                     snapshot *(hub+0x348) (its held set) and the builder's "any input" bytes +0x22b1 (this
//                                     frame) and +0x22b2, one line each time one changes.
//   uiprobe pause                     L2, read only: GameState bits (*(image+0x7bf6e88)+0x10, bit 28 SystemPause), the
//                                     game module's pause counter (*(image+0x7be6318)+0x20) and time scale (+0xc4), the
//                                     game's "UI busy" test (0x3007d70(hub,0)) and the hub's current/pending menu info.
//   uiprobe dialog open PAUSE ROWS [TEXT] | close | read
//                                     L2/L5/L6: the common dialogue with TEXT and ROWS rows (1..7) "Row 1".."Row N", opened
//                                     as the game's own call 0x30f3540 does but with PauseGame PAUSE (0/1) to 0x300d700.
//                                     Rows past 3: the dialogue DataSource's fill (vtable 0x3e67b88 +0x28) gets
//                                     slct_item[3..] nodes after the game's own (0x1b257d0, "true", the label). OnDecide's
//                                     method slot (0x4d0bb18) is swapped: the focused row (0x1b46cf0 of the select view) is
//                                     logged; for the probe's dialogue the menu is quit there (0x1b1eb60), any other
//                                     dialogue goes on to the game's. Both slots go back when the dialogue has closed.
//                                     While it is up the pause readings are logged on change. Refused while a menu is busy.
//   uiprobe pausemenu                 L9-style: the pause menu opener 0x3235df0(*(hub+0x2a0)); logs whether the game opened
//                                     it (pending info changed) or refused it (busy), with the busy test before.
//   uiprobe lock all|dpad|none SECONDS | off
//                                     L3: a player input lock 'UIPR' on player 0's controller (*(*(P+0x70)+0x330)-0x20):
//                                     all functions (0x26ba720) or the D-pad set (0x26ba330, maskA 0x1c..0x1f and
//                                     0x74..0x77, no analog); `none` locks nothing (the control run). The porter's position
//                                     and what the controller has in effect (the OR of every lock, recomputed by 0x268adc0:
//                                     maskA +0x52d8, analog bits +0x5330, maskB +0x5304, +0x5334) each half second; removed
//                                     (0x26b6010) after SECONDS, on `off`, on a changed world and when the module unloads.
//   uiprobe bridge on | off | read    L7 first half: Bridge Link's top-menu status byte *(hub+0x180)+0x29 forced to 0
//                                     (Enabled) each tick while on (the cuff's opener rewrites it); `off` writes the first
//                                     value seen back.
//   uiprobe hud state | dump [MAX] | show LAYER [TEXT] | text TEXT | count SECONDS | off | life SECONDS
//             | fields [ADDR] | set [clone] KEY=V[,V..].. | clone root|infolog [TEXT] | clone off
//                                     G (the runtime HUD study): the HUD canvas H (player 0's view +0x610). Every verb but
//                                     `state` and `life` first puts the probe's HUD update hook in: the info-log logic's
//                                     pre-update slot (vtable 0x3e50228 +0x48, a bare `ret` in the game), so the work below
//                                     runs inside the HUD update, where the game itself mutates elements. `dump` (G1): the
//                                     element tree of both draw-root layers (H+0x1e58: 0 normal, 1 PostMenu) with class,
//                                     resource name, position, size, visibility, opacity, fade and text, MAX elements; when
//                                     the update has not run for 2 s the game thread reads it instead (from=tick). `show`
//                                     (G3/G4): the mod's own HUDTextResource (ctor 0x3638ca0, the info log's TextElements
//                                     Typeface, Style and font size borrowed), instantiated by 0x364f400(res,H,0) and added
//                                     as a draw root of LAYER (0x36fc1b0); a new resource for each element, never freed.
//                                     `text` (G5: markup such as <color name=cyan> or <ds-ficon name=actc_Decide>) sets it
//                                     through 0x3646c40; `count` sets "OpenStrand test N" once a second; `off` hides it
//                                     (0x37028c0) and takes it out of its draw-root list (0x3700820). A changed canvas (G8)
//                                     drops the element without a call and makes a new one if it is still wanted. `life`:
//                                     the canvas address read from the game thread for SECONDS, one line per change.
//                                     A draw root's fade (+0xa8) is constructed 0 and only a parent's attach (0x36fb8d0 ->
//                                     0x3701b80) or a show that changes +0x70 sets it; HUDText's draw (0x363bf00) multiplies
//                                     the colour's alpha by fade and opacity (+0xa0). So `show` hides, then shows (fade 1).
//                                     `fields` (ui1: ours not drawn): every field the draw walk 0x36fdd90 and the text draw
//                                     read, for ours, the clone and a stock HUDText that is drawn (ADDR, else the first
//                                     visible one with text), and the keys where they differ. `set`: pos=X,Y (0x3701e40),
//                                     size=W,H (vtable +0x30), show=0|1 (0x37028c0), vis= anc= dirty= (bytes +0x70 +0x71
//                                     +0xd0), alpha= fade= opacity= (floats +0x8c +0xa8 +0xa0; fade also stops +0xac),
//                                     snap=N, units=A,B,C,D on ours (or the clone). `clone`: the info log's TextElements
//                                     resource made a child (0x36fb8b0) of the layer-0 root (DefaultRoot) or of the info
//                                     log's first line slot's parent, shown, its text set; `clone off` hides it and takes it
//                                     out of its parent (0x3700750).
// Every verb answers with `UIPROBE <verb> ...` lines saying what it did or why it refused.
//
// Pure: the parser, the text conversion, the resource images, the readers on a Sampler, the scan and the Lab on injected
// calls. Windows only: native().
#include "gamelayout.h"
#include "discovery.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
namespace mod::uiprobe {
// ---- Pinned addresses ----
constexpr uint64_t HubGlobal=game::UIHub::Slot;
constexpr uint64_t HubInfoLog=0x48,HubTracker=0x50,HubTimer=0x70,HubTelop=0xa0,HubGuide=0xa8,HubSubtitles=0xd0,HubOrders=0x188,HubInput=0x340;
constexpr uint64_t HubSubtitleFlags=0x3f8,HubSubtitleBusy=0x420,TelopBusy=0xa8;constexpr uint32_t SubtitleBit=1u<<6;
constexpr uint64_t InputHeld=0x1750,InputPressed=0x177c,InputReleased=0x17a8,InputHoldSeconds=0x1858;constexpr size_t InputWords=11,InputFunctions=331;
constexpr uint64_t HubInput2=0x348,InputAnyNow=0x22b1,InputAny=0x22b2;
// Timer HUD data object T and its entries (0x48 bytes, reference counted).
constexpr uint64_t TimerAlloc0=0x30bbc40,TimerAlloc1=0x30bbd40,TimerPurpose=0x30ccd70,TimerShow=0x30cce70,TimerRemove=0x30d4a40;
constexpr uint64_t TimerLists[3]={0x20,0x30,0x40};   // {int count; int capacity; Entry** data} each
constexpr uint64_t EntryKind=0x06,EntryLeft=0x10,EntryTotal=0x14,EntryShown=0x2c;constexpr uint32_t MaxTimerList=256;
// Operation guide.
constexpr uint64_t GuideShowRva=0x3055140,GuideHideRva=0x3054ac0;
constexpr uint64_t GroupVtable=0x3e56e30,ItemVtable=0x3e56dc8,TextVtable=0x3c1e730;
constexpr uint64_t GuideCurrent=0x30,GuideHideAsked=0x122,GuideShownFlag=0x240;
constexpr uint32_t RefCount=0x10000;   // RTTIRefObject +0x18 (the game masks 0x3fffff): never reaches zero
constexpr uint32_t MaxFunction=0x14a,MaxStyle=2,PriorityCommon=2;constexpr size_t MaxGuides=16,MaxTimers=16;
// Mission telop (the order tracker).
constexpr uint64_t PlayerManager=game::PlayerManager::Slot,ManagerCount=game::PlayerManager::Count,ManagerList=game::PlayerManager::Players,
    PlayerNumber=game::Player::Number,PlayerView=game::PlayerGame::View,ViewHud=0x610,HudLogicCount=0x1a8,HudLogics=0x1b0;
constexpr uint64_t TrackerVtable=0x3e56d58,HudTextVtable=0x3f1bc10,TextString=0x150,SetTextRva=0x3646c40;
constexpr uint64_t TrackerState=0x680,TrackerMission=0x80,TrackerTodo=0xd0,MissionStride=0x1f8,TodoStride=0x88,TrackerTodoCount=0x268;
constexpr uint64_t TodoText=0x28,TodoBg=0x30,MissionName=0x20,MissionNameBg=0x28;
constexpr int Missions=3,Todos=3;
// DataSource string tree (node 0x38 bytes: +0 u32 hash, +8 parent, +0x10 int count, +0x18 Node** children, +0x20 u32,
// +0x28 UI string, +0x30 bool has value).
constexpr uint64_t OrdersVtable=0x3e82998,DsRoot=0x28,DsTop=0x90;constexpr uint32_t TopHash=0x47774140;
constexpr uint64_t NodeHash=0x00,NodeParent=0x08,NodeCount=0x10,NodeChildren=0x18,NodeCache=0x20,NodeValue=0x28,NodeHasValue=0x30;
constexpr size_t MaxNodes=4000,MaxDepth=16,MaxChildren=4096,MaxHits=64;
constexpr uint64_t ScanBytesPerTick=32ull<<20,ScanChunk=4ull<<20,ScanTotalCap=16ull<<30;
// Subtitle, info log, telop, strings.
constexpr uint64_t SubtitleRva=0x30551a0,InfoAddRva=0x3084d10,MakeStringRva=0x191ca20,ReleaseRva=0x191cad0;
constexpr size_t MaxText=256,MaxInfoText=160,MaxStringRead=1024,MaxHudText=1024;
constexpr double MaxSeconds=600;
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
constexpr uint64_t EffectMaskA=0x52d8,EffectIntA=0x5330,EffectMaskB=0x5304,EffectIntB=0x5334;
// The HUD canvas H and its elements (G).
constexpr uint64_t CanvasRoots=0x1e58,LayerStride=0x10,CanvasTexts=0x1f20;constexpr int Layers=2;
constexpr uint64_t ElSize=0x20,ElResource=0x28,ElCanvas=0x30,ElChildCount=0x40,ElChildren=0x48,ElVisible=0x70,ElAncestorsVisible=0x71,ElAlpha=0x8c,ElFade=0xa8,ElPosition=0xf0;
constexpr uint64_t ElParent=0x38,ElListA=0x50,ElListB=0x60,ElFlag72=0x72,ElColor=0x80,ElOpacity=0xa0,ElScale=0xa4,ElFadeRate=0xac,ElDirty=0xd0,ElSnap=0xd4,ElUnits=0xd8,ElTransform=0x100;
constexpr uint64_t TxTypeface=0x160,TxStyle=0x168,TxFontSize=0x170,TxLayout=0x1a0,TxBox=0x230;
constexpr uint64_t CloneRva=0x36fb8b0,RemoveChildRva=0x3700750,PositionRva=0x3701e40,SizeSlot=0x30,InfoLogSlot0=0xa0;
constexpr uint64_t ResName=0x20;
constexpr uint64_t VtHudElement=0x3f317a0,VtHudImage=0x3f1bcf0,VtHudLayer=0x3f1bba8,VtHudShader=0x3f31808;   // HudTextVtable above
// The hook: the info-log logic's pre-update slot (DSUIHUDLogicBase handler 0x303dad0 calls vtbl+0x48 every update).
constexpr uint64_t InfoLogVtable=0x3e50228,PreUpdateSlot=0x48,PreUpdateOriginal=0x18e9b10,LogicResource=0x08,LogicCanvas=0x18,InfoLogTextElement=0xc0;
// The mod's text resource (HUDTextResource, 0x100) and the calls that make it an element on screen.
constexpr uint64_t TextResVtable=0x3f1a740,TextResCtorRva=0x3638ca0,StringCopyRva=0x190adf0,FactoryRva=0x364f400,AddRootRva=0x36fc1b0,RemoveRootRva=0x3700820,ShowElementRva=0x37028c0;
constexpr size_t TextResSize=0x100;
constexpr uint64_t LayerResCtorRva=0x3636780,LrChildren=0x68;constexpr size_t LayerResSize=0xc0;constexpr float CanvasWidth=1920.f,CanvasHeight=1080.f;
constexpr uint64_t TrRefs=0x18,TrSnap=0x28,TrPosition=0x40,TrSize=0x50,TrColor=0x80,TrTypeface=0xc0,TrStyle=0xc8,TrFontSize=0xd0,TrMode=0xe8,TrAlign=0xf8;
constexpr size_t MaxHudNodes=5000,DefaultHudNodes=1500,MaxHudDepth=32,MaxHudElements=64;
constexpr double HookIdleSeconds=1,DumpFallbackSeconds=2;

// The first bytes of every function the probe calls (-1: any byte, a rip displacement).
struct Pin {uint64_t rva;std::vector<int16_t> bytes;const char* name;};
const std::vector<Pin>& pins();
// "" or the first pin whose bytes differ (or cannot be read).
std::string checkPins(const discovery::Sampler&,uint64_t base);

// ---- The verb ----
enum class Verb:uint8_t {State,Caption,Info,Timer,Guide,Tracker,Ds,Subtitle,Input,Hud,Pause,Dialog,PauseMenu,Lock,Bridge};
enum class Mode:uint8_t {Show,Off,Dump,Read,Watch,Set,Find,All,Count,Fields,Tune,Clone,Boxed};
// One `hud set` item: KEY and its 1..4 numbers.
struct Tweak {std::string key;std::array<float,4> v{};int n=0;};
struct Command {
    Verb verb=Verb::State;Mode mode=Mode::Show;
    std::u16string text;bool textGiven=false;
    uint32_t colour=0,kind=0,function=0,style=0,mission=0,todo=0;
    double seconds=0;uint64_t address=0;size_t max=MaxNodes;int layer=0;uint32_t rows=0;bool pause=false,all=false,control=false;
    std::vector<Tweak> tweaks;bool clone=false;int parent=0;   // hud set (clone: the clone, not ours); hud clone (0 root, 1 info log; all: clone off)
};
// nullopt: not a `uiprobe` line of this stamp, or malformed (the caller prints usage()).
std::optional<Command> parse(const std::string& line,const std::string& stamp);
const char* usage();
struct Gate {bool lab=false,release=false;};
const char* refusal(const Gate&);   // "" or why not (a release build first)

// UTF-8 to UTF-16 (nullopt: invalid UTF-8 or a control character other than a line feed); `\n` (backslash n) becomes LF.
std::optional<std::u16string> utf16(const std::string&);
std::string utf8(const std::u16string&);   // printable for the log: control characters as `\n`/`?`

// ---- H3: the resource images ----
// One block the mod allocates and never frees: the group (0x60) at +0, the item (0x40) at +0x60, the text resource
// (0x38) at +0xa0, the items array's one pointer at +0xd8 and the UTF-8 text from +0xe0 (no terminator needed).
constexpr size_t GroupAt=0x00,ItemAt=0x60,TextAt=0xa0,ArrayAt=0xd8,BytesAt=0xe0;
struct GuideSpec {uint32_t function=0xf3,style=1;float seconds=10;std::string text;};
// The block's bytes for a block at address `at` (16-aligned) of an image at `base`; empty when the text is longer than
// 0xffff bytes.
std::vector<uint8_t> guideImage(uint64_t at,uint64_t base,const GuideSpec&);

// ---- Readers ----
// A UI string holder (the qword at `holder` points to {refcount, hash, length, ..., UTF-16 from +0x10}).
std::optional<std::u16string> uiString(const discovery::Sampler&,uint64_t holder);
// Player 0's HUD canvas (view +0x610), and its logic whose vtable is image+vtable; why says what stopped it.
std::optional<uint64_t> canvas(const discovery::Sampler&,uint64_t base,std::string& why);
std::optional<uint64_t> hudLogic(const discovery::Sampler&,uint64_t base,uint64_t vtable,std::string& why);
struct TrackerLine {std::string where;uint64_t element=0;std::string text;};   // text: "(not HUDText)" / "(unreadable)" when so
std::vector<TrackerLine> trackerLines(const discovery::Sampler&,uint64_t base,uint64_t logic,int32_t& state);
// The element address of to-do J of mission I (text, or its background).
uint64_t todoElement(uint64_t logic,uint32_t mission,uint32_t todo,bool background);
// Is entry e in any of T's three lists?
bool timerListed(const discovery::Sampler&,uint64_t T,uint64_t e);
// The DataSource check and its tree as log lines (`UIPROBE ds node ...`, then `UIPROBE ds end ...`).
bool looksLikeDataSource(const discovery::Sampler&,uint64_t ds);
std::vector<std::string> dumpTree(const discovery::Sampler&,uint64_t ds,size_t max);
// Player 0's controller (the lock owner): *(*(P+0x70)+0x330)-0x20.
std::optional<uint64_t> controller(const discovery::Sampler&,uint64_t base,std::string& why);
// Its 8 lock slots as `id=... intA=... bits=N` items ("free" for an unused one).
std::string lockTable(const discovery::Sampler&,uint64_t pc);
// The masks the lock verb adds: every function (331 bits) and the D-pad set.
std::array<uint32_t,InputWords> lockMask(bool all);
// What the controller has in effect: `bitsA=N intA=0x.. bitsB=N intB=0x..`.
std::string lockEffect(const discovery::Sampler&,uint64_t pc);
// The pause readings as one line's items.
std::string pauseState(const discovery::Sampler&,uint64_t base);
// The function bits that went on and off between two snapshots.
struct BitChange {std::vector<uint32_t> on,off;};
BitChange diffBits(const std::array<uint32_t,InputWords>& a,const std::array<uint32_t,InputWords>& b);

// ---- G: the HUD canvas ----
// Element tree of both draw-root layers as log lines (`UIPROBE hud tree ...`, one `UIPROBE hud el ...` each, then
// `UIPROBE hud tree end ...`); `from` names who read it. A cycle or a repeated element is listed once.
std::vector<std::string> hudTree(const discovery::Sampler&,uint64_t base,uint64_t H,size_t max,const char* from);
// Is el in H's draw-root list of layer?
bool rootListed(const discovery::Sampler&,uint64_t H,int layer,uint64_t el);
// A top-level element's layout (0x37036d0) writes an identity transform and ignores position and anchor when it has no
// parent, so makeText wraps its text in a layer of our own (a HUDLayerResource with the text as its one child): the layer
// is the draw root, the text is placed inside it. textOf gives the text of a root made that way (the root itself when it has no child).
uint64_t textOf(const discovery::Sampler&,uint64_t root);
// The resource (a HUDTextResource) of the first HUDText in the canvas, hidden or not, whose style name is `style` ("dropshadow" is
// the order tracker's); 0: none. Its typeface and style are what a text of ours borrows to look like that one.
uint64_t textResourceWithStyle(const discovery::Sampler&,uint64_t base,uint64_t H,const std::string& style,std::vector<std::string>* styleNames=nullptr);   // styleNames: every distinct style met
void setBoxedText(bool on);   // lab: false makes the bare parentless text again, to compare

// The writes that make a constructed HUDTextResource the probe's text box (after the constructor, before the factory):
// the reference count, centre-top anchor, position, size, white, the font size, word wrap, centred.
struct Write {uint64_t offset;std::vector<uint8_t> bytes;};
std::vector<Write> textResourceWrites(int32_t fontSize);
// The fields of one element that decide whether it is drawn, as {key, value} in a fixed order (HUDText: its text ones too).
using Fields=std::vector<std::pair<std::string,std::string>>;
Fields elementFields(const discovery::Sampler&,uint64_t base,uint64_t H,uint64_t el);
// `UIPROBE hud fields diff KEY a=.. b=..` for every key whose values differ.
std::vector<std::string> fieldDiff(const char* a,const Fields&,const char* b,const Fields&);
// The first HUDText of the tree (layer 0, then 1) that is drawn now (visible, ancestors visible, alpha, fade and opacity
// above 0, text not empty) and not in skip; 0: none.
uint64_t drawnText(const discovery::Sampler&,uint64_t base,uint64_t H,const std::vector<uint64_t>& skip);
// Index of el among parent's children (-1: not there).
int childIndex(const discovery::Sampler&,uint64_t parent,uint64_t el);
// The byte writes of a field tweak (vis anc dirty alpha fade opacity snap units; empty for pos size show and unknown keys).
std::vector<Write> tweakWrites(const Tweak&);

// ---- H5: the scan, a few chunks a tick ----
struct Region {uint64_t start=0,size=0;};
class Scan {
public:
    void start(std::vector<Region> regions,uint64_t target);
    // Reads up to `budget` bytes through the sampler; true while there is more to read.
    bool step(const discovery::Sampler&,uint64_t budget);
    bool running() const {return running_;}
    const std::vector<uint64_t>& hits() const {return hits_;}
    uint64_t scanned() const {return scanned_;}
    uint64_t unreadable() const {return unreadable_;}
    uint64_t total() const {return total_;}
    uint64_t target() const {return target_;}
private:
    std::vector<Region> regions_;size_t region_=0;uint64_t offset_=0,target_=0,scanned_=0,unreadable_=0,total_=0;bool running_=false;
    std::vector<uint64_t> hits_;std::vector<uint8_t> buffer_;
};

// ---- The game's calls; injected so the tests run game-free ----
struct Native {
    std::function<bool(const std::u16string& title,const std::u16string& body)> caption;   // false: no HUD now
    std::function<void()> captionHide;
    std::function<bool(const std::u16string& text,uint8_t colour)> info;                   // false: no info-log HUD now
    std::function<uint64_t(uint64_t T,uint32_t kind)> timerAdd;                            // the entry (0: none)
    std::function<void(uint64_t entry,const std::u16string& text)> timerText;
    std::function<void(uint64_t entry,bool shown)> timerShow;
    std::function<void(uint64_t entry)> timerRemove;
    std::function<void(uint64_t entry)> timerHold;                                         // +1 on its count, never released
    std::function<bool(uint64_t at,float v)> writeF32;                                     // one float of an entry
    std::function<uint64_t(size_t bytes)> allocate;                                        // 16-aligned, never freed; 0: none
    std::function<bool(uint64_t at,const std::vector<uint8_t>&)> writeBytes;
    std::function<void(uint64_t group)> guideShow;
    std::function<void(uint64_t group)> guideHide;
    std::function<void(uint64_t element,const std::u16string& text)> setText;
    std::function<void(const std::u16string& text,float seconds)> subtitle;
    std::function<std::vector<Region>()> regions;                                          // committed private read-write
    // G: the HUD update hook (once; "" or why not), and the element calls the hook makes inside the HUD update.
    std::function<std::string(class Hud*)> hudHook;
    std::function<uint64_t(uint64_t H,uint64_t stock,const std::vector<Write>&)> makeText;   // the element (0: none)
    std::function<void(uint64_t H,int layer,uint64_t el)> addRoot,removeRoot;
    std::function<void(uint64_t el,bool shown,float fade)> showElement;
    std::function<uint64_t(uint64_t parent,uint64_t res)> cloneElement;                  // the child (0: none)
    std::function<void(uint64_t parent,int index)> removeChild;
    std::function<void(uint64_t el,float x,float y)> setPosition;                          // z and w kept
    std::function<void(uint64_t el,float w,float h)> setSize;
    // Menus: the busy test, the dialogue (opens it and puts its two slots in; "" or why not), its slots back, quitting the
    // menu, the pause menu opener, the input lock calls, one byte written.
    std::function<bool()> busy;
    std::function<std::string(class Dialog*,const std::vector<std::u16string>& rows,const std::u16string& body,bool pause)> dialogOpen;
    std::function<void()> dialogRestore;
    std::function<void()> quitMenu;
    std::function<void()> pauseMenu;
    std::function<void(uint64_t pc,uint32_t id,bool all,const std::array<uint32_t,InputWords>& mask)> lock;
    std::function<void(uint64_t pc,uint32_t id)> unlock;
    std::function<bool(uint64_t at,uint8_t v)> writeU8;
};
// What the dialogue's two hooks share with the game thread (the menu update may not be the mod's tick).
class Dialog {
public:
    // The probe's dialogue is up with these rows (empty: not ours).
    void want(std::vector<std::u16string> rows){std::lock_guard<std::mutex> g(m_);rows_=std::move(rows);chosen_=-1;ds_=0;}
    void clear(){std::lock_guard<std::mutex> g(m_);rows_.clear();}
    bool ours() const {std::lock_guard<std::mutex> g(m_);return !rows_.empty();}
    // The fill hook: the rows to add after the game's three (empty: none or done), once per data source.
    std::vector<std::u16string> extraRows(uint64_t ds);
    void note(const std::string& line){std::lock_guard<std::mutex> g(m_);out_.push_back(line);}
    // OnDecide: true when the dialogue is the probe's (the hook then quits the menu itself).
    bool decided(int row);
    std::vector<std::string> drain(){std::lock_guard<std::mutex> g(m_);auto o=std::move(out_);out_.clear();return o;}
    int chosen() const {std::lock_guard<std::mutex> g(m_);return chosen_;}
private:
    mutable std::mutex m_;std::vector<std::u16string> rows_;int chosen_=-1;uint64_t ds_=0;std::vector<std::string> out_;
};
Native native(const discovery::Sampler&);   // throws off Windows or when a pin differs

// G: what the lab asks of the HUD and what the hook did, shared between the game thread (run/poll) and the HUD update
// (hook, maybe a job worker) under one mutex the game never takes. The hook's lines are logged by the next poll.
class Hud {
public:
    void bind(const Native* n){n_=n;}
    std::vector<std::string> run(const struct Command&,const struct Frame&);
    std::vector<std::string> poll(const struct Frame&);
    // Inside the info log's pre-update: logic is the DSUIInfoLogHUDLogic, now in seconds (any steady clock), thread the id.
    void hook(const discovery::Sampler&,uint64_t base,uint64_t logic,double now,uint32_t thread);
    bool active() const;
    uint64_t element() const;
    uint64_t clone() const;
    uint64_t made() const;
private:
    void hookLocked(const discovery::Sampler&,uint64_t base,uint64_t logic,double now,uint32_t thread);
    void ownLocked(const discovery::Sampler&,uint64_t base,uint64_t logic,double now);
    void cloneLocked(const discovery::Sampler&,uint64_t base,uint64_t logic);
    void tweakLocked(const discovery::Sampler&,uint64_t base);
    uint64_t stockLocked(const discovery::Sampler&,uint64_t base,uint64_t logic,const char* verb);
    mutable std::mutex m_;const Native* n_=nullptr;bool hooked_=false;
    // Asked (game thread).
    bool wantShown_=false;int wantLayer_=0;std::u16string wantText_;double countSeconds_=0;size_t dumpMax_=0;double dumpAsked_=0;
    double lifeUntil_=0;uint64_t lifeCanvas_=0;
    bool wantClone_=false;int cloneParentKind_=0;std::u16string cloneText_;std::vector<std::pair<bool,Tweak>> tweaks_;bool fieldsAsked_=false;uint64_t fieldsAt_=0;
    uint64_t cloneEl_=0,cloneParent_=0;std::u16string cloneShown_;
    // Done (hook).
    uint64_t calls_=0,canvas_=0,el_=0;int layerIn_=-1;std::u16string shownText_;uint32_t thread_=0;size_t made_=0;
    double countStart_=-1;bool madeRefusal_=false;int threadChanges_=0;std::vector<std::string> out_;
    // Watched (poll).
    uint64_t pollCalls_=0;double callsChanged_=0;bool idle_=false;
};

struct Frame {
    const discovery::Sampler* s=nullptr;uint64_t base=0,world=0;bool inWorld=false;double now=0;   // seconds
    std::optional<uint8_t> device;   // EDSInputDeviceType of the porter's input source, when read
    std::optional<std::array<double,3>> position;   // the porter's
};
class Lab {
public:
    void bind(Native n){n_=std::move(n);bound_=true;hud_.bind(&n_);}
    bool bound() const {return bound_;}
    std::vector<std::string> run(const Command&,const Frame&);
    // Each tick on the game thread: the timer's seconds, the watches, the scan; a changed world drops the timer.
    std::vector<std::string> frame(const Frame&);
    bool active() const {return timer_.entry||trackerUntil_>0||inputUntil_>0||scan_.running()||hud_.active()||dialogUp_||lock_||bridgeOn_;}
    // Module unload: the input lock removed, the dialogue's slots back.
    std::vector<std::string> shutdown();
    Hud& hud(){return hud_;}
    uint64_t timerEntry() const {return timer_.entry;}
    size_t guides() const {return guides_.size();}
    size_t timersMade() const {return timersMade_;}
    uint64_t lastDataSource() const {return ds_;}
private:
    struct Timer {uint64_t T=0,entry=0,world=0;double until=0,total=0;};size_t timersMade_=0;
    std::vector<std::string> stopTimer(const Frame&,const char* why);
    uint64_t hub(const Frame&) const;
    Native n_;bool bound_=false;Timer timer_;
    std::vector<uint64_t> guides_;
    double trackerUntil_=0;std::vector<std::string> trackerLast_;
    double inputUntil_=0;std::optional<std::array<uint32_t,InputWords>> inputLast_;
    Scan scan_;uint64_t ds_=0;
    Hud hud_;
    struct InputSnap {uint64_t at=0,at2=0;std::array<uint32_t,InputWords> held{},pressed{},released{},held2{};int anyNow=-1,any=-1;};
    std::optional<std::array<uint32_t,InputWords>> input2Last_;int anyLast_=-2;
    std::optional<InputSnap> readInput(const Frame&) const;
    double inputHoldNext_=0;
    Dialog dialog_;bool dialogUp_=false,dialogSeen_=false;double dialogSince_=0;std::string pauseLast_;
    std::vector<std::string> endDialog(const char* why);
    struct Lock {uint64_t pc=0,world=0;double until=0,next=0;bool all=false,control=false;};std::optional<Lock> lock_;
    std::vector<std::string> unlock(const char* why);
    bool bridgeOn_=false;std::optional<uint8_t> bridgeSaved_;int bridgeLast_=-1;
};
// Puts the HUD update hook's slot and the dialogue's slots back (module unload); true when one was in.
bool shutdown();
// The production tap on the same HUD update (hudtext's glue, mod_runtime_hudtext.cpp): fn(ctx, logic) runs inside every HUD update
// (the info log's pre-update, logic is its DSUIInfoLogHUDLogic: +0x18 the canvas, +0x08 its resource). The slot is put in once, by
// this call or by the probe, whichever is first; hudTapOff stops the calls (the slot stays until shutdown()). "" or why not.
using HudTap=void(*)(void* ctx,uint64_t logic);
std::string hudTapOn(const discovery::Sampler&,HudTap fn,void* ctx);
void hudTapOff();
}
