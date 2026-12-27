#pragma once
// "I have seen this before" (docs/reference/features/veteran.md): what the game shows a player again and again, gone through by itself. Four
// parts, each its own setting, all off by default, each this player's own (nothing is sent, nobody else is affected):
//  - the camera that swings round to the scanner when BTs are near: the game's own option for it (OdradekDemoSkip) and the marks that it was seen;
//  - the cards with tips on the right of the picture: the game's own option for them (ShowTutorialTelop), at never;
//  - the pages after a delivery: the game's own auto-skip, which it switches off again at every delivery, held on, and its last page confirmed;
//  - cutscenes: the game's own skip, asked by itself, for the scenes it repeats (its own list of them) or for all that can be skipped.
// Every step still runs, so what a delivery or a scene gives is given. Pure: the reads and writes are the caller's.
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
namespace mod::flow {
using Read=std::function<bool(uint64_t at,void* out,size_t n)>;
using Write=std::function<bool(uint64_t at,const void* from,size_t n)>;
enum class Scenes : uint8_t { Off, Repeated, All };
std::optional<Scenes> scenesOf(const std::string&);
const char* scenesName(Scenes);
// Build 13300582 (game_offsets.md, "What a player sees again and again").
constexpr uint64_t OptionCameraOnce=36,PlayerSeen=0x10382;                    // EDSPlayerProfileValueType::OdradekDemoSkip; two marks side by side
constexpr uint64_t PlayerDemo=0x20708;                                    // DSPlayerSystem: the scripted camera or gesture he is in, 0 none
constexpr uint64_t HubResults=0x288,ResultsVtable=0x3e90138,OrderPageVtable=0x3e90218,PorterPageVtable=0x3e90298,MenuVtable=0x3e8ed10;
constexpr uint64_t ResultsAuto=0x22,ResultsPart=0x28,ResultsParts=0x38,ResultsCount=0x48,ResultsNow=0x58,ResultsOrder=0x60,ResultsPorter=0x68,PageMenu=0x30,PageDone=0x40,MenuUp=0xa8,MenuBusy=0xa9,MenuNext=0x141;
constexpr uint64_t SceneList=0x7c0b010;constexpr size_t ScenesListed=400;     // the scenes the game counts how often they were seen: 16 bytes each
// The camera at BTs: the option byte (in the profile's table) and the marks. true: something was written (a load brings the save's own back).
class Camera {
public:
    bool tick(const Read&,const Write&,uint64_t options,uint64_t player);
    void restore(const Write&);                                              // the option as he had it
    bool on() const {return was_.has_value();}
private:
    uint64_t at_=0;std::optional<uint8_t> was_;
};
// The cards with tips: the option (Tips Display in its Game options) is 0 always, 1 each once, 2 never; the reader 0x3056a07 shows none at 4 either.
constexpr uint64_t OptionTips=58;constexpr uint8_t TipsNever=2,TipsNone=4;    // EDSPlayerProfileValueType::ShowTutorialTelop
class Tips {
public:
    bool tick(const Read&,const Write&,uint64_t options);                    // true: written now
    void restore(const Write&);                                              // the option as he had it
private:
    uint64_t at_=0;std::optional<uint8_t> was_;
};
// The pages after a delivery. results: the hub's object, 0 none. What was done now.
enum class Page : uint8_t { None, Held, Confirmed };
class Results {
public:
    // code: the image's address of an RVA (its vtables tell the objects).
    Page tick(const Read&,const Write&,uint64_t results,const std::function<uint64_t(uint64_t rva)>& code);
private:
    uint64_t confirmed_=0;
};
// Is this scene on the game's list of repeated ones. list: its address.
class Listed {
public:
    bool has(const Read&,uint64_t list,const std::array<uint8_t,16>& root);
private:
    std::string all_;
};
// When a scene is to be skipped by itself: once it has begun, after `wait` (a leader's group hears of his cutscene two seconds after it began).
class Skipper {
public:
    static constexpr uint64_t AloneMs=400,GroupMs=3000,AgainMs=4000;static constexpr unsigned Most=8;
    // true: skip it now. Once for a scene, and again while it still runs: some go on under the same name after a film in them (live vtb2: cs00_s00500).
    bool ask(uint64_t occurrence,bool active,bool skippable,bool wanted,bool others,uint64_t now);
private:
    uint64_t occurrence_=0,since_=0;bool seen_=false;unsigned asked_=0;
};
}
