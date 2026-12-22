#pragma once
// The Strandbox overlay: outlines, labels and the building controls drawn over the game's finished picture, only while a
// player builds from the air. The game thread publishes what to draw (Scene) and where the camera is; the proxy calls
// mod_overlay_present on the game's present thread before the picture is shown (redirect/overlay_hook.h). That thread reads
// no game memory and waits for nothing: a frame that cannot be drawn at once goes out without the overlay.
// Drawing: Dear ImGui (vendor/imgui). Places are the game's axes (z up), metres; colours 0xAABBGGRR.
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>
namespace mod::overlay {
using Vec3=std::array<double,3>;
struct Ring { Vec3 at;float radius=1;uint32_t color=0xffffffff;float width=2;bool fill=false; };
struct Line { std::vector<Vec3> points;uint32_t color=0xffffffff;float width=2;bool closed=false; };
struct Label { Vec3 at;std::string text;uint32_t color=0xffffffff; };
struct Scene {
    std::vector<Ring> rings;std::vector<Line> lines;std::vector<Label> labels;
    std::string title,rules,action,say;                           // the draft's name; what the main button does now; a message
    bool good=false;                                         // the message says that it was done, not why not
    bool ready=false;                                       // the main button does something
    std::vector<std::string> categories;size_t category=0;  // the shelves of things, and the open one
    std::string before,item,after;                          // the things in the hand: the one before, this one, the next
    std::string asks,typed;                                 // while something is written: what is asked, and the text so far
    std::vector<std::pair<std::string,std::string>> keys;   // a button and what it does
};
struct Camera { Vec3 at{};std::array<float,9> rotation{};float fov=70; };   // rows right, forward, up; the field of view across, degrees
void publish(std::shared_ptr<const Scene>);     // nullptr: nothing is drawn
void camera(const Camera&);                     // every frame
bool drawing();                                 // the overlay has drawn a frame lately: the game's own caption is not needed
std::string trouble();                          // why it cannot draw, "" when it can (or has not tried)
// Where a place is on a picture of w by h: x, y and the depth in metres (behind the camera: not above 0).
std::array<double,3> project(const Camera&,const Vec3&,double w,double h);
}
