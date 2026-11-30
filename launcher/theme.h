#pragma once
// The OpenStrand launcher's look, without a window: the palette (the brand colours of the join page, docs/join/index.html,
// dark for the launcher and light for the page), the spacing and type scale, the DPI arithmetic and the contrast helper
// that theme_test.cpp checks for every text and background pair. theme_win.h draws with these values; nothing here
// includes a Windows header, so the test runs on the build machine.
#include <cstdint>
#include <string>
#include <vector>

namespace launcher::theme {

struct Rgb {
    uint8_t r=0,g=0,b=0;
    constexpr bool operator==(const Rgb& o) const {return r==o.r&&g==o.g&&b==o.b;}
    constexpr bool operator!=(const Rgb& o) const {return !(*this==o);}
};
constexpr Rgb hex(uint32_t v){return Rgb{uint8_t((v>>16)&255),uint8_t((v>>8)&255),uint8_t(v&255)};}
constexpr uint32_t packed(Rgb c){return (uint32_t(c.r)<<16)|(uint32_t(c.g)<<8)|c.b;}

// Every colour a screen uses. The first block is the brand palette itself (join page tokens); the rest is derived from it
// by `derive`, so a control state can never use a colour that was not checked for contrast.
struct Palette {
    Rgb bg,card,ink,dim,rule,accent,onAccent,bad;   // brand: window, field and raised surface, text, quiet text, hairlines, accent, text on accent, errors
    Rgb warn,ok;                                    // status: a caution, a success (the accent)
    Rgb hover,pressed;                              // a secondary control under the pointer / pressed: card moved towards the ink
    Rgb accentHover,accentPressed;                  // the primary control under the pointer / pressed
    Rgb selection,selectionInk;                     // a chosen list row or option: the accent at low strength over the card, and its text
    Rgb disabledInk;                                // text of a control that cannot be used (exempt from the 4.5:1 rule, 3:1 here)
    bool highContrast=false;                        // the colours are the system's (Windows high-contrast mode)
};

// What Windows supplies in high-contrast mode (GetSysColor of the same names).
struct SystemColours {Rgb window,windowText,grayText,highlight,highlightText,buttonFace,buttonText;};

// `a` moved towards `b` by `percent` (0..100), per channel, rounded.
Rgb mix(Rgb a,Rgb b,int percent);
// WCAG 2.x relative luminance and contrast ratio (1..21).
double luminance(Rgb c);
double contrast(Rgb a,Rgb b);
// Black or white, whichever reads better on `c`.
Rgb readableOn(Rgb c);

Palette dark();
Palette light();
Palette highContrast(const SystemColours& s);
// Fills the derived colours of a palette whose brand block is set.
Palette derive(Palette p);

// One text colour on the surface it is drawn over, with the ratio it must reach (4.5 for text, 3 for large or
// disabled text and controls).
struct Pair {std::string name;Rgb text,surface;double minimum;};
std::vector<Pair> textPairs(const Palette& p);

// ---- Spacing and type, in logical pixels at 96 DPI; `scale` turns them into device pixels.
struct Spacing {int hairline=1,xs=4,s=8,m=12,l=16,xl=24,xxl=32;};
constexpr Spacing spacing{};
struct Sizes {   // controls: heights of rows, so every page agrees
    int field=34,button=38,primaryButton=42,checkRow=28,labelRow=22,listRow=30,tab=44,header=92,help=76,margin=24,scrollbar=10,radius=6,focusRing=2;
};
constexpr Sizes sizes{};
struct TypeStyle {int px;int weight;};   // pixel height at 96 DPI and the weight (400 regular, 600 semibold)
struct TypeScale {TypeStyle caption{13,400},body{15,400},strong{15,600},heading{17,600},title{22,600};};
constexpr TypeScale type{};

constexpr int StandardDpi=96;
// Device pixels for a logical size at `dpi`, rounded half away from zero (the DPI is at least 48, so a positive size never becomes 0).
int scale(int logical,int dpi);
// The logical size of device pixels (the inverse, rounded the same way).
int unscale(int device,int dpi);
// The DPI to use: a value outside 48..960 (a failed query) is the standard 96.
int sanitiseDpi(int dpi);
// The least a window may be, in logical pixels.
constexpr int MinWindowWidth=900,MinWindowHeight=700,DefaultWindowWidth=980,DefaultWindowHeight=780;

// How a status line is shown: ordinary text, a result worth noting (the accent), a caution or an error.
enum class Tone {Normal,Good,Warn,Bad};
// Reads a sentence the launcher shows as a status: refusals, failures and unreachable servers are errors.
Tone toneOfStatus(const std::string& text);

}
