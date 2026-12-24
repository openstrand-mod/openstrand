#pragma once
// A camera a job may place (docs/design/film.md): for some seconds the picture is what is seen from there. The words of the document;
// what it shows from its first moment to its last is film.h. Header-only and pure. A name that jobs have used stays.
#include <cstddef>
#include <cstdint>
#include <string>
namespace mod::shotkinds {
inline constexpr const char* Asset="camera";
struct Kind { const char* id;const char* title;const char* what; };
inline constexpr Kind Moves[]={
    {"nearer","Slowly nearer","It goes toward what it looks at."},{"still","Stands still","Nothing moves but what is in the picture."},{"back","Slowly back","More and more comes into sight."},
    {"left","To the left","Past what it looks at."},{"right","To the right","Past what it looks at."},{"up","Up","It rises and looks down more and more."},{"round","Round it","In a wide curve around what it looks at."}};
struct Glass { const char* id;const char* title;const char* what;double across; };                // across: degrees, side to side; 0 as whoever builds sees it
inline constexpr Glass Lenses[]={{"wide","Wide","A lot of the land.",84},{"normal","Normal","As you see it now.",0},{"long","Long","From far away, close up.",26}};
inline int move(const std::string& id){for(size_t i=0;i<sizeof Moves/sizeof *Moves;++i)if(id==Moves[i].id)return int(i);return -1;}   // -1: no such one
inline int lens(const std::string& id){for(size_t i=0;i<sizeof Lenses/sizeof *Lenses;++i)if(id==Lenses[i].id)return int(i);return -1;}
constexpr unsigned SecondsMin=2,SecondsMax=20,SecondsDefault=5;constexpr size_t TextMax=160,Most=40;constexpr int TiltMax=89;
struct Shot { unsigned seconds=SecondsDefault;std::string move="nearer",lens="normal",text;bool operator==(const Shot& o) const {return seconds==o.seconds&&move==o.move&&lens==o.lens&&text==o.text;} };
}
