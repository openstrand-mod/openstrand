#pragma once
// How the overlay looks (overlay.h Scene): the same drawing for the game's picture and for a file (overlay_shot.cpp).
#include "overlay.h"
struct ImFont;
namespace mod::overlay::ui {
struct Fonts { ImFont* text=nullptr;ImFont* bold=nullptr;ImFont* icons=nullptr; };
Fonts fonts(const std::string& folder);         // the ones that come with Windows, from its folder of fonts; into ImGui's context
void widen(const Fonts&,const std::string& folder,unsigned scripts,unsigned& have,const std::string& code);   // the scripts they do not have (tongue.h), from the same folder
void draw(const Scene&,const Camera&,float w,float h,const Fonts&,double seconds);   // between ImGui's NewFrame and Render
}
