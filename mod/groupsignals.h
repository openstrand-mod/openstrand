#pragma once
// Signals between players in group play (config `group_signals`, opt-in; README "Signals in group play"). The partner
// path tells its partner when the porter is down, caught by BTs or calling out (vitals.h, notice.h), plays a voice
// line from the partner's body for a shout and shows his blood and stamina on his name tag (signals.h). Group play
// gets the same for every player near, without a message of its own: everything travels in the presence each game
// already publishes once a tick through the relay's broadcast mode (core/broadcast.h, crowd.h).
//
//   flags    Down, Caught and Call are already in every presence (vitals.h Reporter, CallReporter). Watch turns the
//            players' flags into lines for the info log ("Ann is down.", "... is back on his feet.", "... has been
//            caught by BTs.", "... got free.", "... is calling out.") and into the shouts to voice from their bodies:
//            each player's own edges, only while he is shown and within NoticeMetres, never this porter's own id, at
//            most LinesPerMinute lines and VoicesPerMinute voices for everybody;
//   gauges   presence bytes 92 and 93 (the core's health and stamina, 255 when not sent: CORE.md) carry this porter's
//            blood and stamina as a percent in bits 0..6 (UnknownPercent when not read) and "carrying too much" and
//            "off balance" in bit 7 of each. GaugeSender keeps them steady (a percent moves by Step or more, a state
//            after HoldMs); vitalsOf reads them back, and Tags paces each player's tag text (signals.h label, LabelPacer).
//
//   help     a player near who is down or caught gets a HUD marker of its own on him (hudmarkers.h, a third set with the
//            game's "fainted" or "restrained" MULE icon) for as long as his presence says so: helpMarks, each tick.
//
// The bodies' poses for down, caught and resting are others.h drive (the same flags), not here.
#include "hudmarkers.h"
#include "notice.h"
#include "signals.h"
#include <array>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>
namespace mod::groupsignals {
// ---- Gauges in presence ---------------------------------------------------------------------------------------------
constexpr uint8_t Nothing=255,UnknownPercent=127,StateBit=0x80;
// One byte: percent 0..100 (signals::Unknown or anything over 100: UnknownPercent) and the state bit.
inline uint8_t gauge(uint8_t percent,bool state){return uint8_t((percent>100?UnknownPercent:percent)|(state?StateBit:0));}
// What a player's presence bytes say: nothing when neither byte holds anything (255 is the core's "not sent"; a byte
// with an unknown percent and no state says nothing either), else his vitals (signals::Unknown for a percent not read).
std::optional<signals::Vitals> vitalsOf(uint8_t health,uint8_t stamina);
// This porter's gauges as the two bytes to publish. A percent moves only when the value read is Step or more away from
// what is published (empty and full exactly), a state only after it has lasted HoldMs.
class GaugeSender {
public:
    static constexpr uint64_t HoldMs=600;static constexpr int Step=5;
    std::pair<uint8_t,uint8_t> tick(uint64_t now,const signals::Raw&);
    const signals::Vitals& shown() const {return want_;}
private:
    struct Held { bool value=false,seen=false;uint64_t since=0;bool step(uint64_t now,bool v); };   // the same hold as the gauges'
    signals::Vitals want_{};Held over_,unsteady_;
};
// The rates of the porter's status component S = *(entity + 0x54e0) (testmode.h; game_offsets.md "Blood, stamina and
// battery: the real values", live 2026-11-19): blood S+0xc0 of S+0xc4, stamina S+0x110 of S+0x104. A pair is read only
// when both are finite, the maximum is over 0 and at most testmode::GaugeCeiling, and the value is 0 or more and not
// over the maximum.
std::optional<float> rate(float value,float maximum);
signals::Raw readGauges(const discovery::Sampler&,uint64_t status);

// ---- Flags of the players near --------------------------------------------------------------------------------------
// One other player as this game shows him this tick: shown (his presence arrives, he is not in a private room or
// cutscene, this game is not gated), his presence flags, how far he is (metres; < 0 when not known).
struct Seen { uint64_t id=0;std::string name;bool shown=false;uint16_t flags=0;double metres=-1;std::array<double,3> at{}; };   // at: game axes (z up)
struct Line { notice::Kind kind=notice::Kind::Down;uint64_t id=0;std::string name; };
struct Step { std::vector<Line> lines;std::vector<uint64_t> voices; };
class Watch {
public:
    static constexpr double NoticeMetres=300,ShoutMetres=80;
    static constexpr uint64_t CallGapMs=8000,VoiceGapMs=4000,MinuteMs=60000;
    static constexpr size_t LinesPerMinute=12,VoicesPerMinute=12;
    // One tick with every other player the crowd shows. A player who is not in the list, or is beyond NoticeMetres or
    // his distance is not known, is forgotten (nothing told: he went out of reach); one who is not shown keeps his state
    // and nothing is told of him until he is shown again. What is told: Down when Down rises, Up when it falls after
    // Down was told; Caught when Caught rises, Free when it falls after Caught was told and he is not down; Call when
    // Call rises, at most once every CallGapMs for one player. Up and Free are always told (they close a line that was);
    // the others take a place among LinesPerMinute and are dropped beyond it. voices: the players whose call started
    // within ShoutMetres, at most once every VoiceGapMs each and VoicesPerMinute in all. `self` is never told.
    Step tick(uint64_t now,uint64_t self,const std::vector<Seen>&);
    size_t watched() const {return players_.size();}
    uint64_t dropped() const {return dropped_;}
private:
    struct Player { bool down=false,caught=false,calling=false,downTold=false,caughtTold=false,called=false,voiced=false;uint64_t lastCall=0,lastVoice=0; };
    static bool room(std::deque<uint64_t>&,size_t most,uint64_t now);
    std::map<uint64_t,Player> players_;std::deque<uint64_t> lines_,voices_;uint64_t dropped_=0;
};
// ---- Markers on the players near who need help ----------------------------------------------------------------------
// The HUD marks for this tick: one for each other player shown here within Watch::NoticeMetres whose presence says Down
// (a "down" mark) or else Caught (a "caught" mark), at his place (game axes); none for `self`, a player not shown, one
// beyond reach or of unknown distance, or a place that is not finite. Nothing is remembered: a mark goes with the flag.
// Ids: hudmarkers::helpId (a tag per state, 48 bits of the player id), so the HUD restyles each with its state's icon.
std::vector<mod::hudmarkers::Mark> helpMarks(uint64_t self,const std::vector<Seen>&);
// Each player's tag text (signals.h label: "Ann  B90 S40 heavy"), a new text at most every LabelPacer::GapMs; players
// not kept are forgotten.
class Tags {
public:
    const std::u16string& text(uint64_t id,uint64_t now,const std::u16string& name,const signals::Vitals*);
    void keep(const std::set<uint64_t>& ids);
    size_t size() const {return pacers_.size();}
private:
    std::map<uint64_t,signals::LabelPacer> pacers_;
};
}
