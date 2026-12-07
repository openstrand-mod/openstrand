#pragma once
// Notices: lines in the game's own info log (the message feed at the side of the screen): story and group decisions,
// the other players' pings, chat, signals (down, caught, calling) and likes, the server's lines about this player's builds.
// The game's info-log queue takes a finished text (game_offsets.md "Info log"); the mod adds an entry there and nothing
// else: no table item, no saved state.
#include "discovery.h"
#include "gamelayout.h"
#include "colours.h"
#include <cstdint>
#include <deque>
#include <functional>
#include <string>
namespace mod::notice {
struct Api {
    // true: queued in the game's info log; false: no HUD now. icon: PlainIcon or LikeIcon (the game's own icon numbers).
    std::function<bool(const std::u16string& text,uint8_t icon)> show;
    std::function<bool(const colours::Text&,uint8_t)> showColoured;
};
enum class Kind : uint8_t {Liked,Down,Up,Caught,Free,Call,Strand,Route,Test,Chat,Ping,Story};
enum class Priority : uint8_t {Ordinary,Story};
constexpr uint8_t PlainIcon=0,LikeIcon=3;   // "20 minutes have passed." / "{1} Like(s) received from {0}."
uint8_t icon(Kind);
// The text of the kinds that say a player's name (Liked, Down, Up, Caught, Free, Call); the name is cleaned like the name
// tag's (printable, no markup characters), "Your partner" without one. The other kinds carry finished lines: empty.
std::u16string text(Kind,const std::string& playerName);
class Notifier {
public:
    // Notices are GapMs apart; ordinary notices the HUD does not take expire after GiveUpMs. Story notices retry
    // every RetryMs until accepted, wait through loading/cutscenes, and go before ordinary notices.
    static constexpr uint64_t GapMs=2500,ChatGapMs=400,RetryMs=1000,GiveUpMs=30000;static constexpr size_t MaxPending=4;
    Notifier(Api api,std::function<void(const std::string&)> log):api_(std::move(api)),log_(std::move(log)){}
    // One call per game-thread tick. inWorld: the porter is in the world and no game event runs (nothing is shown
    // otherwise, but what is queued is told afterwards).
    void tick(uint64_t nowMs,bool inWorld);
    // Story and group decisions have their own FIFO, without the ordinary queue's size or age limit. Consecutive
    // identical waiting lines share one entry and are shown with a count (" (x3)") to contain repeated spam.
    void story(const std::u16string& line,uint64_t nowMs);
    // A finished line about this player's builds on the server (strand_notices.h), through the same queue.
    void strand(const std::u16string& line,uint64_t nowMs){add(Kind::Strand,{},nowMs);pending_.back().line=line;}
    // A finished line about this player's route challenge (route.h, docs/ROUTES.md), through the same queue, with the
    // chat's gap (a start together counts down one line a second).
    void route(const std::u16string& line,uint64_t nowMs){add(Kind::Route,{},nowMs);pending_.back().line=line;}
    // A finished line of test mode (testmode.h): that it is on, a set of crates dropped.
    void test(const std::u16string& line,uint64_t nowMs){add(Kind::Test,{},nowMs);pending_.back().line=line;}
    // A finished line of text chat (chat.h), with a shorter gap than the other notices.
    void chat(const std::u16string& line,uint64_t nowMs,uint32_t rgb=0,size_t units=0){add(Kind::Chat,{},nowMs);pending_.back().line=line;pending_.back().rgb=rgb;pending_.back().units=units;}
    // A finished line about another player's ping (grouppings.h), with the chat's gap.
    void ping(const std::u16string& line,uint64_t nowMs,uint32_t rgb=0,size_t units=0){add(Kind::Ping,{},nowMs);pending_.back().line=line;pending_.back().rgb=rgb;pending_.back().units=units;}
    // Something another player did that is worth a line of its own, by name (Liked: his like has just been given to this
    // porter; Down, Up, Caught, Free, Call: groupsignals.h).
    void event(Kind kind,const std::string& playerName,uint64_t nowMs){add(kind,playerName,nowMs);}
    size_t pending() const {return pending_.size()+story_.size();}
    unsigned shown() const {return shown_;}
private:
    struct Entry {Kind kind;std::string name;std::u16string line;uint64_t since=0,nextTry=0;uint32_t rgb=0;size_t units=0;uint64_t repeats=1;size_t offset=0;};
    Entry& add(Kind kind,const std::string& name,uint64_t now,Priority priority=Priority::Ordinary);
    Api api_;std::function<void(const std::string&)> log_;std::deque<Entry> pending_,story_;
    uint64_t lastShown_=0;unsigned shown_=0;
};
// Pinned build: the UI owner global and the UI clock global (its double at +0xd0), DSUIInfoLogHUDLogic's vtable, its
// queue (100 entries of 0x28 bytes, count at +0xfa0) and the slim lock (SRWLOCK) the game takes around an add. A notice
// looks like the game's plain messages ("20 minutes have passed."): icon 0 (3 for a like), colour 0, sound 3, shown in the same
// states; NoticeId is the id the mod's entries carry (no table item has it).
constexpr uint64_t UiClockSlot=game::GameModule::Slot,HudVtable=0x3e53850,Queue=0x28,QueueLock=0xfd0;
constexpr uint8_t Colour=0,Sound=3;constexpr uint32_t States=0x8201,NoticeId=0x434f4f50;
// The game's info-log queue for the pinned build (signatures checked); throws when it cannot be verified.
Api nativeApi(discovery::Sampler&);
}
