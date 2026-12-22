#pragma once
// The game's own songs: its music player's tracks (title, artist, length), and playing one anywhere in the world, stopping it, one after another.
// Read from the resources the game has loaded; played as a race plays its music (the track's race sound, DSRaceMissionBGMResource) through the
// game's own SoundManager. Nothing of the game's music is in this mod. docs/reference/features/jobs.md "Songs"; the build's places and what was
// tried live: game_offsets.md "Songs".
#include "codepins.h"
#include "discovery.h"
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
namespace mod::music {
// Build 13300582: the music player's system resource; the races' shared resources with their list of songs; the SoundManager and its calls: make an
// instance (manager, node, resource, flags), place (manager, instance, matrix, speed), play, is it playing, stop over so many ms, destroy (manager,
// instance*).
constexpr uint64_t SystemSlot=0x7c0d6e0,RaceSlot=0x7c0b000,RaceShared=0x28,RaceSongs=0x2b8,SongCount=0x20,SongList=0x28,SongSound=0x20;
constexpr uint64_t ManagerSlot=0x7ae8700,Create=0x1db61a0,Place=0x1dc70d0,Play=0x1dbe850,Playing=0x1dbbe90,StopOver=0x1dc8290,Destroy=0x1dc5320;
// DSMusicPlayerSystemResource, -TrackResource, -AlbumResource, LocalizedTextResource (RTTI offsets).
constexpr uint64_t SysTracks=0x30,TrackId=0x20,TrackSeconds=0x24,TrackAlbum=0x30,TrackTitle=0x38,TrackRace=0x48,AlbumArtist=0x30,TextBytes=0x20,TextLength=0x28,ResourceGuid=0x08;
constexpr size_t TracksMost=256;
struct Track { uint32_t id=0;std::string title,artist;unsigned seconds=0;uint64_t sound=0; };   // sound: what the race plays, 0 not loaded
class Reader {
    const discovery::Sampler& s_;
public:
    explicit Reader(const discovery::Sampler& s):s_(s){}
    std::vector<Track> tracks() const;               // empty: the game has not loaded them
    std::string text(uint64_t resource) const;       // a LocalizedTextResource's, in the player's language
};
struct Api {   // on the game thread
    std::function<uint64_t(uint64_t sound,const std::array<double,3>& at)> play;            // the instance, 0 refused
    std::function<void(uint64_t instance,const std::array<double,3>& at)> place;            // where it is heard from, game axes
    std::function<bool(uint64_t instance)> playing;
    std::function<void(uint64_t instance,unsigned ms)> stop;
    std::function<void(uint64_t instance)> destroy;                                         // once it no longer plays
};
// One song at a time in this game: the last one fades out as the next begins, and each instance is given back once it is silent. It is heard from
// where who listens is: left at the world's middle it is silent (live sky3), so `hear` moves it along.
class Deck {
public:
    static constexpr unsigned FadeMs=2500;static constexpr uint64_t GiveUpMs=15000,BeginMs=3000;
    explicit Deck(Api a):api_(std::move(a)){}
    bool play(const Track&,uint64_t now);            // false: it cannot be played here; what played goes on
    void stop(uint64_t now,unsigned ms=FadeMs);
    void step(uint64_t now);
    void hear(const std::array<double,3>& at);
    uint32_t song() const {return song_;}            // 0: none
private:
    struct Old { uint64_t instance=0,since=0; };
    Api api_;uint64_t instance_=0,since_=0;uint32_t song_=0;std::vector<Old> old_;std::array<double,3> at_{};
};
const codepins::Table& pins();
Api nativeApi(const discovery::Sampler&);   // throws with why not
}
