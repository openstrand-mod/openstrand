#pragma once
// How the story cutscenes of the others are watched together (docs/reference/features/cutscene-follow.md "Watching together"):
// the choice (off, near, anywhere), the distance and the shortest cutscene that moves anyone, the length of a row, and the guard
// that stops every automatic move around a private room. Pure: no game, no I/O. cutfollow.h decides with these; the glue
// (mod_runtime_follow.cpp) reads the game and the server's rule.
//
// The lengths and the guard come from Stranded Together (TrollTaylor/stranded-together@781ee2a, native/mod/scene_rules.hpp "GitHub
// issue #27: fewer teleports", story_catalogue.hpp DemoRowSeconds / RootSeconds / RootRoomPassage), re-made for many players
// (CREDITS.md).
#include "../data/story/native/story_catalogue.hpp"
#include <cstdint>
#include <string>
namespace mod::cutwatch {
// off: nobody's cutscene starts or moves anyone (this game neither plans nor follows). near: a cutscene a friend within the
// distance starts is started here (and Sam brought to it when its scene is not loaded); beyond the distance nothing happens here.
// anywhere: every cutscene is followed, from any distance in the same area (the behaviour before the choice).
enum class Mode:uint8_t {Off,Near,Anywhere};
const char* modeName(Mode);
bool parseMode(const std::string&,Mode&);   // "off" | "near" | "anywhere"
constexpr double DefaultNearM=120,NearMaxM=100000;     // the distance in metres; 0: no limit
constexpr int DefaultShortS=15,ShortMaxS=600;          // under this many seconds nobody is moved; 0: off
struct Settings {Mode mode=Mode::Near;double nearM=DefaultNearM;int shortS=DefaultShortS;};

// The server's rule `cutscene_watch` (players | off | near | anywhere), read from the policy answer like the story rules: a lost or
// malformed answer keeps the last good one until it is stale, a server that does not know the rule means `players`.
constexpr uint64_t PolicyAgeMs=60000;
class Policy {
public:
    void read(const std::string& body,uint64_t nowMs);
    // The rule in force: "players" (before any answer, when stale, or on an older server) or one of the modes.
    std::string rule(uint64_t nowMs) const;
private:
    std::string rule_="players";uint64_t at_=0;bool read_=false;
};
// The mode in force: the server's rule when it names one, else this player's own (an unknown own value is `near`).
Mode effective(const std::string& rule,const std::string& own);

// ---- Lengths and passages -----------------------------------------------------------------------------------------------
// A root sequence's StopFrame counts 60 frames a second. A demo row's length is its longest root in the table (a row plays its
// roots one after another); under one second, or no root, it is not known (-1).
constexpr double StopFramesPerS=60.0,LengthMinS=1.0;
double rowSeconds(int demoRow);
// A runtime root's length: its demo row's, else its own StopFrame; -1 not known.
double rootSeconds(const uint8_t* rootGuid);
// Shorter than `shortS` seconds (0 off). An unknown length (< 0) counts as long.
bool tooShort(double lengthS,int shortS);
// A private room's passage: a root of the room's class, or the lift's cut-ins (sqCs50S00910 to 00914).
bool roomPassage(const uint8_t* rootGuid);

// ---- The move guard -----------------------------------------------------------------------------------------------------
// No automatic move of this game's Sam while this player or the leader of the cutscene is in a private room, for AfterRoomMs after
// either left one, or while a private-room passage plays (and AfterRoomMs after it). A refused move is dropped, never made later.
constexpr double AfterRoomMs=10000;
struct GuardIn {
    bool room=false;double leftAgoMs=-1;       // this game's Sam is in a private room now / left one this long ago (-1: not this session)
    bool passage=false;double passageAgoMs=-1; // a private-room passage plays here now / ended this long ago
    bool leader=false;                          // the leader's plan says his room or passage guard held when he said it
};
const char* guardWhy(const GuardIn&);   // nullptr: no guard; else why the move is refused
// This game's own room and passage history: feed it every tick.
class Tracker {
public:
    void feed(double nowMs,bool room,bool passage);
    GuardIn in(double nowMs) const;
    bool guarded(double nowMs) const {return guardWhy(in(nowMs))!=nullptr;}
private:
    bool room_=false,passage_=false;double leftAt_=-1,passageEndAt_=-1;
};

// ---- The line for a player who is not brought ------------------------------------------------------------------------------------
// "Bea started a cutscene 340 m north-east. You keep playing." (otherArea: "in another area" in place of the distance and direction).
// `name` is what the server calls the leader (control characters dropped, cut to 16 characters; empty: "A friend").
// The leader's name as a line says it: no control characters, 16 characters at most; "A friend" when it has none.
std::string friendName(const std::string&);
std::string toldText(const std::string& name,bool otherArea,double metres,double east,double north);

// ---- The plan's guard on the wire ----------------------------------------------------------------------------------------
// The plan's area is a whole number the server takes from -1 to 32000, and the areas of the game are below 2000. A leader whose
// guard holds says his area plus GuardAreaOffset: an older game reads another area and does not follow (it never moves), a newer
// one reads the guard. No field is added, so every server takes the plan as before.
constexpr int GuardAreaOffset=20000;
int encodeArea(int area,bool guarded);
int decodeArea(int wireArea,bool& guarded);
}
