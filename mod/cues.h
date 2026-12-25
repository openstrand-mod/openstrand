#pragma once
// The short sounds of a job (docs/reference/features/jobs.md, "Sounds"): the game's own, each for about what the game itself plays it for, named by the file it is in and its UUID.
// The files are asked for while a job is loaded and let go after it; nothing of them is in this mod. Box is pure (what is here, what plays, what is given back); the game's side is
// Api, the songs' (music.h) and the files' (gamefile.h).
#include "gamefile.h"
#include "music.h"
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
namespace mod::cues {
enum class Cue : uint8_t { Crystal, Boon, Blood, Checkpoint, Like, Ready, Go, Done };
constexpr unsigned Count=8;
struct Sound { Cue cue;const char* file;const char* uuid;unsigned longest; };        // longest: seconds after which it is over whatever it says
inline constexpr const char* Items="ds/sounds/wwise_graph_sound_resource/sfx/special/items/sd_sfx_items_all";
inline constexpr const char* Race="ds/sounds/wwise_graph_sound_resource/interface/hud/race/sd_sfx_hud_race_all";
inline constexpr const char* Likes="ds/sounds/wwise_graph_sound_resource/interface/hud/sns/sd_hud_sns_sound_all";
inline constexpr Sound Sounds[]={
    {Cue::Crystal,Items,"0853754225a14046a3476f8981f9bd24",4},                        // Sam's own, when he gets chiral crystals (DSPlayerEntityResource GetChiral)
    {Cue::Boon,Items,"9f7c4d4226c54d13b611ae6a07b893bc",4},                           // ... a memory chip (GetMemoryChip)
    {Cue::Blood,Items,"d59f3a3257bb498d9c3feac8a7b14fd9",4},                          // ... a cryptobiote (GetCrypt)
    {Cue::Checkpoint,Race,"c35b30d2b7254a5c967d44c073e091e9",4},                      // a race's hologram
    {Cue::Like,Likes,"49aaf736d52e434c8adfef6c246d1b9d",3},                           // a like
    {Cue::Ready,Race,"750d9615bff34ad6a5c1af9c6c1ef363",8},                           // a race's start, before it
    {Cue::Go,Race,"732b3fa64c674373a7cb4a00dfd8b788",7},                              // ... and at it
    {Cue::Done,"ds/sounds/wwise_graph_sound_resource/music/race_track_music/sd_race_track_music_all","2adf1bf39b7c4b26af692e44d5eff590",12}};   // ... and at the end of it
inline const Sound& of(Cue c){return Sounds[size_t(c)<Count?size_t(c):0];}
struct Api {
    gamefile::Files files;
    std::function<uint64_t(uint64_t sound,const std::array<double,3>& at)> play;            // the instance, 0 refused
    std::function<bool(uint64_t instance)> playing;
    std::function<void(uint64_t instance,unsigned ms)> stop;
    std::function<void(uint64_t instance)> destroy;                                         // once it no longer plays
};
constexpr size_t Together=8;constexpr uint64_t SameMs=60,LetGoMs=20000,BeginMs=1500;        // so many at once at most; the same one again no sooner; the files are kept a while after the last job
class Box {
public:
    explicit Box(Api a):api_(std::move(a)){}
    void want(bool on,uint64_t now);                                     // a job is loaded, or none
    bool play(Cue,const std::array<double,3>& at,uint64_t now);          // false: it is not here (yet), or too many play
    void stop(Cue,unsigned ms);                                          // what is left of it fades out
    void step(uint64_t now);
    size_t here() const;                                                 // how many of them are loaded
    bool idle() const;                                                   // no file is asked for and nothing sounds: it can go
    size_t sounding() const {return plays_.size();}
    std::string why() const {return why_;}                               // the first one that did not come, "" none
private:
    struct One { uint64_t file=0,object=0,last=0;bool failed=false; };
    struct Play { uint64_t instance=0,since=0;Cue cue=Cue::Crystal;bool seen=false; };
    Api api_;std::array<One,Count> all_{};std::vector<Play> plays_;uint64_t offAt_=0;bool on_=false;std::string why_;
};
Api nativeApi(const discovery::Sampler&);                                // throws with why not
}
