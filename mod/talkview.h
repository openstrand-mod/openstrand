#pragma once
// A conversation with somebody of a job (docs/design/people.md): what is said is written as it is spoken, an answer at the end is
// chosen from a list, and the camera stands beside Sam and looks at who speaks. Pure: mod_runtime_people.cpp holds the camera and
// the keys, overlay_ui.cpp draws it.
#include "flycam.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::talkview {
using Vec3=flycam::Vec3;
constexpr double LettersPerSecond=46,WidePerSecond=19;          // of the usual alphabets; of Japanese, Chinese and Korean
constexpr uint64_t PauseMs=240,ShortPauseMs=110,DeafMs=160;      // after a sentence; after a comma; a line just begun hears no key
enum class Key : uint8_t { No,On,Back,Up,Down,First,Second,Third };
class Talk {
public:
    struct End { bool over=false,heard=false;unsigned answer=0; };   // heard: to the last line; answer: from 1, 0 none was asked for. Else he walked away
    Talk()=default;
    Talk(std::vector<std::string> lines,std::vector<std::string> answers,uint64_t now);
    size_t line() const {return line_;}
    bool lastLine() const {return line_+1>=lines_.size();}
    const std::string& text() const;
    const std::vector<std::string>& answers() const {return answers_;}
    size_t shown(uint64_t now) const;                            // so many letters of it are written
    const std::vector<uint64_t>& when() const {return when_;}    // ms from its beginning (`from`) to each letter
    uint64_t from() const {return from_;}
    bool whole(uint64_t now) const;                              // all of them
    bool speaks(uint64_t now) const {return !whole(now);}
    bool asks(uint64_t now) const;                               // the last line is written, and wants an answer
    unsigned chosen() const {return chosen_;}                    // from 0
    End press(Key,uint64_t now);
private:
    void begin(size_t line,uint64_t now);
    std::vector<std::string> lines_,answers_;size_t line_=0;unsigned chosen_=0;uint64_t from_=0;std::vector<uint64_t> when_;   // when_: ms from the line's beginning to each letter
};
// ---- The camera ----
constexpr double Metres=2.05,CloseMetres=1.15,Across=42;         // from the face; at least; the lens, degrees
constexpr uint64_t InMs=750,OutMs=600,NodMs=650;                 // to its place, back again, and how long it stays after an answer
using Free=std::function<bool(const Vec3& from,const Vec3& to)>;   // nothing solid between them
// Where it stands: beside the line from the face to his head, so that he is not in the way; higher for somebody who sits or lies, and
// where something in front of them would hide all but their eyes.
// `high`: the face over the ground they are on. nullopt: there is no room for it.
std::optional<flycam::View> shot(const Vec3& face,const Vec3& his,double high,const Free&,std::optional<double> front={});   // front: which way somebody looks who cannot turn round to him, because they sit (radians, 0 along y): from before them then
// The same `ms` later: slowly nearer.
flycam::View drift(const flycam::View&,const Vec3& face,double ms);
// A longer lens, and what is far behind the face not sharp. u 0..1: from the game's own to this one; `from`: how far across the game's sees, in degrees.
flycam::Lens lens(double from,double u,double metres);
}
