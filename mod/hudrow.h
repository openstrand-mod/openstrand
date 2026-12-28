#pragma once
// Native action-HUD rows for build 13300582. Shared by the product hand-over prompt and promptlab.
// Presentation only: no input dispatch, mission notification or cargo calls. Every native target is pinned.
#include "codepatch.h"
#include "buildsel.h"
#include "codepins.h"
#include "discovery.h"
#include "gamelayout.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
namespace mod::hudrow {
using Vec3=std::array<double,3>;
constexpr size_t MaxRowText=256;
using RowText=std::array<uint16_t,MaxRowText+1>;
std::optional<RowText> rowText(const std::string& hex);
std::optional<uint32_t> rowKey(uint32_t vk);
// ---- the direct HUD row (research "R3", "R4") ----
// The call at RowSite (inside 0x27da050) is `call 0x27d1460` with the pad operator P in rcx; the mod's function calls it, then adds
// its row. RowStub is twelve 0xcc padding bytes before 0x27da050 that hold `mov rax,hook; jmp rax`.
constexpr uint64_t RowSite=0x27da09b,RowProducer=0x27d1460,RowStub=0x27da044;
// 0x27da094..0x27da09f: mov rcx,[rbx+0x420]; call rel32 (target 0x27d1460).
constexpr uint8_t RowSiteBytes[12]={0x48,0x8b,0x8b,0x20,0x04,0x00,0x00,0xe8,0xc0,0x73,0xff,0xff};
// The Xbox build: the call is at 0x28a69d0 (`mov rcx,[rsi+0x420]` before it), the twelve padding bytes are the last of the
// fifteen before the function at 0x28a54b0, and the row helpers are inlined into the producer (checked in place, below; the
// mod's own writes are xboxrows).
constexpr image::BuildOnly XboxRowStub={"xbox",0x28a54a4};
// The player-action object's vtable (the object at the player state's +0x828, 0xca0 bytes on both builds): 0x3d82080 on the pinned
// build, 0x4484c98 on the Xbox build (31 of the 33 slots with a mapped function hold the mapped function there; its constructor
// 0x289d620 is the pair of 0x27806f0 and the player state's setup allocates it the same way).
constexpr uint64_t ActionVtableRva=0x3d82080;
constexpr image::BuildOnly XboxActionVtable={"xbox",0x4484c98};
inline uint64_t actionVtable(const image::Base& base){
#ifndef MUTANT_HANDPROMPT_ACTION_VTABLE
    return buildsel::xbox(base)?base.only(XboxActionVtable):base+ActionVtableRva;
#else
    return base+ActionVtableRva;
#endif
}
constexpr uint8_t RowProducerBytes[8]={0x40,0x55,0x53,0x56,0x48,0x8d,0xac,0x24};
// The game's row helpers, pinned by their first bytes: 0x30495b0 add(A,i,header24), 0x3046810/30/50 availability/executed/feedback
// (A,i,u8), 0x3046870 progress (A,i,f32), 0x302fe70 remove (A,i).
constexpr uint64_t RowAdd=0x30495b0,RowAvail=0x3046810,RowExec=0x3046830,RowFeedback=0x3046850,RowProgress=0x3046870,RowRemove=0x302fe70;
constexpr uint8_t RowAddBytes[16]={0x40,0x57,0x48,0x83,0xec,0x20,0x83,0xb9,0x20,0x02,0x00,0x00,0x00,0x49,0x8b,0xf8};
constexpr uint8_t RowAvailBytes[18]={0x83,0xfa,0x08,0x7d,0x0c,0x48,0x63,0xc2,0x48,0xc1,0xe0,0x06,0x44,0x88,0x44,0x08,0x49,0xc3};
constexpr uint8_t RowExecBytes[18]={0x83,0xfa,0x08,0x7d,0x0c,0x48,0x63,0xc2,0x48,0xc1,0xe0,0x06,0x44,0x88,0x44,0x08,0x4a,0xc3};
constexpr uint8_t RowFeedbackBytes[18]={0x83,0xfa,0x08,0x7d,0x0c,0x48,0x63,0xc2,0x48,0xc1,0xe0,0x06,0x44,0x88,0x44,0x08,0x4b,0xc3};
constexpr uint8_t RowProgressBytes[15]={0x83,0xfa,0x08,0x7d,0x23,0xc5,0xf8,0x57,0xc0,0xc5,0xf8,0x2f,0xc2,0x77,0x0c};
constexpr uint8_t RowRemoveBytes[16]={0x83,0xfa,0x08,0x7d,0x57,0x45,0x33,0xc9,0x48,0x63,0xd2,0x48,0xc1,0xe2,0x06,0x48};
// The Xbox build has no row helper functions: what they do is inlined into the producer, on the same layout. The mod does it
// itself on the row memory (A: the action source, i: 0..7), each a no-op for i>=8 as the game's helpers are.
namespace xboxrows {
void add(void* A,int i,const void* header);   // not while A+0x220 is set; not when the header is the row's own (a changed row sets +0x48, clears +0x4d)
void available(void* A,int i,uint8_t v);void executed(void* A,int i,uint8_t v);void feedback(void* A,int i,uint8_t v);
void progress(void* A,int i,float v);          // clamped to 0..1
void remove(void* A,int i);                     // the empty row: zeroes, both descriptors {7,-1,0}
}
// The places in the Xbox producer the layout above is read from, checked byte for byte.
const std::vector<codepins::OnlyPin>& xboxRowPins();
/// The producer and the row helpers as code pins; the Xbox build has its own producer head and no helpers.
const codepins::Table& rowCode();
// U = *(image+HudGlobal), A = *(U+HudActionSource): eight rows from A+0x20, stride 0x40; A+0x220 is the source mode (non-zero: special).
constexpr uint64_t HudGlobal=game::UIHub::Slot,HudActionSource=game::UIHub::ActionSource,RowsAt=0x20,RowStride=0x40,ActSpecialMode=0x220;constexpr int RowCount=8;
// Offsets inside a row: the 0x24-byte header (token, action, label, two 0xc descriptors {source u8, function u32 at +4, style u32 at +8}) then the state.
constexpr uint64_t RowToken=0x00,RowAction=0x04,RowLabelAt=0x08,RowDesc1=0x0c,RowDesc2=0x18,RowProgressAt=0x24,RowActive=0x28,RowAvailable=0x29,RowExecuted=0x2a,RowFeedbackAt=0x2b,RowShownAt=0x2c,RowTextsAt=0x30;
// The pad operator P: the producer draws only while *(*(P+0x1158)+0x5369)!=0, and reads the input source from *(*(P+0x1158)+0x3d10)+5 (a null device gives 7).
constexpr uint64_t PadInput=0x1158,InputDevice=0x3d10,PlayByte=0x5369,InputSourceAt=5;
// The source byte is EDSInputDeviceType: 0 None, 1 Keyboard_QWERTY, 2 Keyboard_AZERTY, 3..7 gamepads (live 2026-12-03:
// a keyboard porter whose HUD shows the F and 1-4 keycaps reads 1).
constexpr uint8_t SourceQwerty=1,SourceAzerty=2;
#ifndef MUTANT_HANDPROMPT_QWERTY
inline bool keyboardSource(uint8_t s){return s==SourceQwerty||s==SourceAzerty;}
#else
inline bool keyboardSource(uint8_t s){return s==0;}   // the first reading: 0 taken for keyboard/mouse
#endif
constexpr uint8_t SourceNone=7;constexpr uint32_t FunctionNone=0xffffffffu,MaxFunction=0x14a,ModToken=0x4f535201u;
constexpr uint32_t DetailsToken=0x4f535202u;
constexpr size_t HeaderSize=0x24,MaxRowBodies=16;constexpr double MaxRangeM=1000,RowConeDeg=45;
using Header=std::array<uint8_t,HeaderSize>;
// The header as 0x302b940 initialises it (both descriptors source 7, function -1, style 0), then token, action, label and the first
// descriptor {source, function, style 0}.
Header makeHeader(uint32_t token,uint32_t action,uint32_t label,uint8_t source,uint32_t function);
// "" or why a row's label (the 0x27a2030 table's accepted set) or function (the EDSFunction range) is refused.
std::string validateRow(uint32_t label,uint32_t function);
// The row to write: the one already holding the mod's token (still active), else the first inactive one; -1: all eight are in use.
int pickRow(const uint8_t active[RowCount],const uint32_t token[RowCount]);
// What the hook asks for (published by the game thread) and sees of the world (refreshed every tick).
struct RowContent {uint32_t label=0,function=0;RowText text{};uint32_t vk=0;bool glyphOff=false;};
struct RowRequest : RowContent {bool on=false,gated=false;uint32_t body=0,gen=0;double range=0;bool details=false;RowContent detail;
    bool keyboardOnly=false,strict=false;}; // product: no guessed glyph or partially applied pair
struct RowPicture {bool play=false,porterOk=false;uint64_t world=0;Vec3 pos{};float fwd[2]{};uint32_t bodies=0;Vec3 at[MaxRowBodies]{};};
struct RowSelection {bool ok=false;const char* why="";double dist=0,angleDeg=0;};
// The mod's own selector: body N within range (planar) of the porter and inside the 45 degree cone of the porter's heading.
RowSelection rowSelect(const RowRequest&,const RowPicture&);
struct RowEvent {enum Kind:uint8_t {Showing,Stopped,Refused} kind=Showing;const char* why="";int row=-1;uint32_t label=0,function=0;};
// Requests/pictures and renderer diagnostics cross callbacks under a mutex. The producer's event ring has one writer.
class RowBoard {
public:
    struct Appearance {uint32_t gen=0;bool showing=false;std::string refusal;};
    static constexpr unsigned Slots=4,Ring=32;
    void publish(const RowRequest& r){std::lock_guard<std::mutex> l(mutex_);req_=r;}
    void publish(const RowPicture& p){std::lock_guard<std::mutex> l(mutex_);pic_=p;}
    RowRequest request() const {std::lock_guard<std::mutex> l(mutex_);return req_;}
    RowPicture picture() const {std::lock_guard<std::mutex> l(mutex_);return pic_;}
    void appearance(Appearance a){std::lock_guard<std::mutex> l(mutex_);appearance_=std::move(a);}
    Appearance appearance() const {std::lock_guard<std::mutex> l(mutex_);return appearance_;}
    void inspect(){inspect_.store(true,std::memory_order_release);}
    bool inspecting(){return inspect_.exchange(false,std::memory_order_acq_rel);}
    void keycaps(){keycaps_.store(true,std::memory_order_release);}
    bool keycapping(){return keycaps_.exchange(false,std::memory_order_acq_rel);}
    void report(std::vector<std::string> lines){std::lock_guard<std::mutex> l(mutex_);for(auto& line:lines)if(lines_.size()<128)lines_.push_back(std::move(line));}
    std::vector<std::string> reports(){std::lock_guard<std::mutex> l(mutex_);auto v=std::move(lines_);lines_.clear();return v;}
    void push(const RowEvent& e){const unsigned h=head_.load(std::memory_order_relaxed);if(h-tail_.load(std::memory_order_acquire)>=Ring)return;ring_[h%Ring]=e;head_.store(h+1,std::memory_order_release);}
    bool pop(RowEvent& e){const unsigned t=tail_.load(std::memory_order_relaxed);if(t==head_.load(std::memory_order_acquire))return false;e=ring_[t%Ring];tail_.store(t+1,std::memory_order_release);return true;}
private:
    mutable std::mutex mutex_;RowRequest req_;RowPicture pic_;RowEvent ring_[Ring];std::vector<std::string> lines_;Appearance appearance_;
    std::atomic<bool> inspect_{false},keycaps_{false};std::atomic<unsigned> head_{0},tail_{0};
};
// Renderer item offsets are relative to logic+0x228*i (not the source record).
constexpr uint64_t RowLogicVtable=0x3e438a8,RowUpdate=0x304ae20,RowUpdateSlot=RowLogicVtable+0x58;
constexpr uint64_t RenderStride=0x228,RenderSource=0x80,RenderText=0xd0,RenderCaution=0xd8,RenderGlyph=0x108;
constexpr uint64_t RenderToken=0x238,RenderString=0x258,RenderActive=0x268,TextString=0x150;
constexpr uint64_t TextVtable=0x3f1bc10,ImageVtable=0x3f1bcf0;
constexpr uint64_t StringCtor=0x191ca20,StringRelease=0x191cad0,TextSet=0x3646c40,KeyLookup=0x328eb00,ImageSet=0x363b5f0;
// HUDElement fade opacity / rate; HUDImage draw multiplies its alpha by FadeAt. Neither changes text layout.
constexpr uint64_t FadeAt=0xa8,FadeSet=0x3701b80;
using Fade=std::array<float,2>;
// xbox: that build's own bytes (-1 any) where they are not the pinned build's; noXbox: the Xbox build has it inlined into its callers,
// so it is absent there by design and the mod does the same work itself (xboxkeys).
struct RowPin {uint64_t rva;std::array<uint8_t,16> bytes;std::vector<int16_t> xbox={};bool noXbox=false;};
constexpr uint64_t KeyEntryCtor=0x3288ed0,KeyEntryUpdate=0x3297040,KeyPairRelease=0x3289c40;
constexpr uint64_t IconReferences=0x20,TextureUuid=0x10;   // an input icon's two texture references; a texture resource's UUID
constexpr uint64_t KeyHelpVtable=0x3e9d108,KeyCodeVtable=0x3e9c410,InputIconVtable=0x3e9c2c8;
extern const std::array<RowPin,10> RenderPins;
std::string checkRowRenderer(const discovery::Sampler&,mod::ImageBase base);
struct RowRenderNative {
    std::function<void(uint64_t,const RowText&)> text;
    std::function<void(uint64_t,uint64_t)> nativeText; // element, address of native WString handle
    std::function<uint64_t(uint64_t,const std::array<uint32_t,4>&)> key; // manager, binding -> normal UITexture
    std::function<void(uint64_t,uint64_t)> image;
    std::function<uint64_t()> extraKey; // only after the checked native lookup misses, on an owned glyph
    std::function<bool(uint64_t)> hideGlyph; // checked 0x3701b80(image,0,0.0f), committed writable image
    std::function<bool(uint64_t,const Fade&)> restoreFade; // exact saved opacity/rate, committed writable image
};
// Restore BEFORE the original renderer, hide AFTER it. Snapshots are bounded to two images per logical row.
// Cleanup re-reads the item's image pointer, exact types, resource and UUID; it never writes through a stale pointer.
class RowGlyphs {
public:
    void restore(const discovery::Sampler&,mod::ImageBase base,const RowRenderNative&);
    std::string step(const discovery::Sampler&,mod::ImageBase base,uint64_t logic,const RowRequest&,const RowPicture&,const RowRenderNative&);
    std::vector<std::string> reports(){auto out=std::move(lines_);lines_.clear();return out;}
private:
    struct Saved {uint64_t logic=0,image=0,resource=0,offset=0;std::array<uint8_t,16> uuid{};Fade fade{};};
    std::vector<Saved> saved_;std::array<std::string,2> last_{};std::vector<std::string> lines_;
    void report(unsigned row,const std::string&);
};
// What the Xbox build inlines of the glyph and keycap work: the image's set (ImageSet is a null check before ImageTexture, and
// the mod never sets a null texture), the keycap entry's update (0x3297040) and its pair's release (0x3289c40).
constexpr uint64_t ImageTexture=0x3646da0,KeyHandleSet=0x328f470,KeyHandleStop=0x328c7a0;
constexpr uint32_t KeyHandleSize=0x48;
// The key-help resource in the UI hub's resource collection (hub + 0x388): +0x328 on the pinned build (0x30004b0), +0x338 on the
// Xbox build (its entry update 0x385a060 and action icon 0x3858930 read it there, with the same lists inside).
inline uint64_t keyHelpAt(const image::Base& base){
#ifndef MUTANT_XBOXKEYS_HELP_AT
    return buildsel::xbox(base)?0x338:0x328;
#else
    (void)base;return 0x328;
#endif
}
const codepins::Table& xboxKeyPins();
const std::vector<codepins::OnlyPin>& xboxKeyPlaces();
// A separate 0x30-byte runtime entry, never inserted into a native hash table. Only its two streaming pairs are native-owned.
using KeyEntry=std::array<uint64_t,6>;
struct KeycapNative {
    std::function<void(KeyEntry&,const std::array<uint32_t,4>&)> construct;
    std::function<void(KeyEntry&,uint64_t)> update; // DSUIInputIconResource
    std::function<void(uint64_t*)> release;        // one pair, reverse construction order
};
namespace xboxkeys {
struct Calls {
    std::function<uint64_t(uint64_t handle,uint64_t reference)> set;   // 0x3861610: the texture, or the game's placeholder while it loads
    std::function<void(uint64_t handle)> stop,destroy,free;             // 0x38612f0(handle,0); 0x38611c0; the sized delete 0x3decab0(handle,0x48)
};
void update(const Calls&,KeyEntry& entry,uint64_t icon);   // both textures; a reference without a UUID, or no handle, is left alone
void release(const Calls&,uint64_t* pair);                  // the texture forgotten, then the handle stopped, taken out and destroyed
}
class ExtraKeycap {
public:
    ExtraKeycap()=default;
    ExtraKeycap(const ExtraKeycap&)=delete;
    ExtraKeycap& operator=(const ExtraKeycap&)=delete;
    uint64_t step(const discovery::Sampler&,mod::ImageBase base,uint64_t world,const KeycapNative&,uint32_t key=0x6b);   // an EKeyCode; H unless told
    void sync(const discovery::Sampler&,mod::ImageBase base,uint64_t world,const KeycapNative&);
    void applied(){if(!applied_){report("applied: owned key texture on action row glyph");applied_=true;}}
    void reset(const KeycapNative&); // callback serialized; also before DLL unload
    std::vector<std::string> reports(){auto out=std::move(lines_);lines_.clear();return out;}
private:
    void report(const std::string&);
    KeyEntry entry_{};bool constructed_=false,attempted_=false,loaded_=false,applied_=false;
    std::array<uint64_t,4> epoch_{};uint32_t key_=0;std::string last_;std::vector<std::string> lines_;
};
std::array<uint32_t,4> keyboardBinding(uint32_t key);
// Once a valid keyboard table can be read, report its loaded normal keycaps once per hook installation.
class KeycapReport {
public:
    void again(){logged_=false;}
    std::vector<std::string> step(const discovery::Sampler&,mod::ImageBase base);
private:
    bool logged_=false;
};
// Called only after the original renderer update, using fresh pointers; never retains game object pointers.
std::string renderRow(const discovery::Sampler&,mod::ImageBase base,uint64_t logic,const RowRequest&,const RowPicture&,const RowRenderNative&);
struct RowNative;
// Complete a callback's overrides. Strict requests roll back the pair on any refusal, then refresh native items.
std::string renderPair(const discovery::Sampler&,mod::ImageBase base,uint64_t logic,const RowRequest&,const RowPicture&,
                       const RowRenderNative&,RowGlyphs&,const RowNative&,const std::function<void()>& refresh);
std::vector<std::string> rowElements(const discovery::Sampler&,mod::ImageBase base,uint64_t logic);
// The game's row helpers, injected so the tests run game-free.
struct RowNative {
    std::function<void(uint64_t A,int i,const Header&)> add;
    std::function<void(uint64_t A,int i,uint8_t v)> available,executed,feedback;
    std::function<void(uint64_t A,int i,float v)> progress;
    std::function<void(uint64_t A,int i)> remove;
};
// The hook's state, touched only by the thread that runs the producer: once per producer call (after it) with the pad operator P.
class RowShow {
public:
    void step(const discovery::Sampler&,mod::ImageBase base,uint64_t P,const RowRequest&,const RowPicture&,const RowNative&,RowBoard& out);
    bool showing() const {return showing_;}
    int row() const {return index_;}
private:
    bool showing_=false;int index_=-1;const char* refused_=nullptr;uint32_t actionFor_=0xffffffffu,actionGen_=0,action_=0;uint64_t actionP_=0;bool actionOk_=false;
};
// The pinned bytes of the call site, the stub padding (free or already the mod's), the producer and the six helpers; "" or why not.
std::string checkRowSite(const discovery::Sampler&,mod::ImageBase base);
// What `row dump` prints.
std::vector<std::string> rowDumpLines(const discovery::Sampler&,mod::ImageBase base);
// The hook's installation, injected (Windows: the call site rewritten to the mod's function).
struct RowHook {std::function<std::string(RowBoard&)> install;std::function<void()> uninstall;std::string unavailable;};
RowHook rowHook(const discovery::Sampler&);   // throws off Windows
// Install as one transaction (one codepatch::Group): a write refusal puts back the sites and padding written before it
// and returns its reason.
std::string patchHooks(const discovery::Sampler&,mod::ImageBase base,uint64_t producer,uint64_t renderer,codepatch::Group&);
std::vector<std::string> rowShutdown();         // restores hooks/opacity and returns cleanup reports for the caller's log
constexpr double RowRemindS=60;
// Read-only player-controller/state/action chain, with exact vtables. Unknown returns SourceNone.
uint8_t inputSource(const discovery::Sampler&,mod::ImageBase base,uint64_t porter);
}
