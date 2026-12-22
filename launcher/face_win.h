#pragma once
// The face's window (face.h): one window with Direct3D 11, the mouse, the keyboard and a controller, drawn from a timer so it goes on while the
// launcher waits in a question or a window of its own. What the player did reaches `act` between two frames, never inside one.
#include "face.h"
#include <windows.h>
#include <functional>
namespace launcher::facewin {
struct Calls {
    std::function<face::Scene()> scene;                    // what there is to show now
    std::function<void(const face::Act&)> act;             // what the player did
    std::function<void(float w,float h)> sized;            // the window's inside, in logical pixels (first call: before the first frame)
    std::function<void(int dpi)> scaled;
    std::function<std::vector<face::Act>(const face::Fonts&,float w,float h,float scale,double seconds)> picture;   // another picture than the launcher's (Setup); scene is not asked then
    std::function<void()> closing,front;                   // its close box; it came to the front
};
// False: this PC cannot (no Direct3D 11, no fonts); `why` says it, and the launcher shows its own controls.
bool open(HINSTANCE,const wchar_t* title,int icon,float w,float h,float leastW,float leastH,int show,Calls,std::string& why);
bool on();
HWND window();
void draw();                                               // one frame now
void still(bool);                                          // a game runs: nothing moves and few frames are drawn
void close();
}
