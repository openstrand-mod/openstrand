#include "theme.h"
#include <algorithm>
#include <cctype>
#include <cmath>

// Mutants: MUTANT_THEME_* (theme_test.cpp must fail on each).
namespace launcher::theme {

Rgb mix(Rgb a,Rgb b,int percent) {
    percent=std::clamp(percent,0,100);
    auto one=[&](int x,int y){return uint8_t((x*(100-percent)+y*percent+50)/100);};
    return Rgb{one(a.r,b.r),one(a.g,b.g),one(a.b,b.b)};
}

double luminance(Rgb c) {
    auto lin=[](uint8_t v){double s=v/255.0;return s<=0.03928?s/12.92:std::pow((s+0.055)/1.055,2.4);};
    #ifdef MUTANT_THEME_LUMINANCE
    return (lin(c.r)+lin(c.g)+lin(c.b))/3;            // plain average: wrong weights
#else
    return 0.2126*lin(c.r)+0.7152*lin(c.g)+0.0722*lin(c.b);
#endif
}
double contrast(Rgb a,Rgb b) {
    double x=luminance(a),y=luminance(b);
    if(x<y)std::swap(x,y);
    return (x+0.05)/(y+0.05);
}
Rgb readableOn(Rgb c){return contrast(Rgb{0,0,0},c)>=contrast(Rgb{255,255,255},c)?Rgb{0,0,0}:Rgb{255,255,255};}

Palette derive(Palette p) {
    bool darkGround=luminance(p.bg)<0.5;
    Rgb pole=p.ink;                                        // controls move towards the ink, whichever way round the palette is
    #ifdef MUTANT_THEME_STATES
    p.hover=p.card;                                   // a hovered control must look different
#else
    p.hover=mix(p.card,pole,darkGround?9:7);
#endif
    p.pressed=mix(p.card,pole,darkGround?16:14);
    p.accentHover=mix(p.accent,pole,darkGround?14:12);     // lighter on dark, darker on light: the ink pole in both
#ifdef MUTANT_THEME_PRESSED
    p.accentPressed=mix(p.accent,p.bg,92);            // the pressed primary sinks into the window: its dark text is unreadable
#else
    p.accentPressed=darkGround?mix(p.accent,p.bg,28):mix(p.accent,p.ink,30);
#endif
    p.selection=mix(p.card,p.accent,darkGround?26:16);
    p.disabledInk=mix(p.card,p.dim,darkGround?62:84);
    p.selectionInk=p.ink;p.ok=p.accent;
    return p;
}

Palette dark() {
    Palette p;
    p.bg=hex(0x111517);p.card=hex(0x181d20);p.ink=hex(0xe7ecea);
#ifdef MUTANT_THEME_DIM
    p.dim=hex(0x6f7b7e);                              // too faint on the window
#else
    p.dim=hex(0xa4b0b3);
#endif
   p.rule=hex(0x2b3337);
    #ifdef MUTANT_THEME_ACCENT
    p.accent=hex(0x5cc3ca);
#else
    p.accent=hex(0x5cc3c9);
#endif
    p.onAccent=hex(0x0b1416);p.bad=hex(0xec8a80);p.warn=hex(0xe3b866);
    return derive(p);
}
Palette light() {
    Palette p;
    p.bg=hex(0xf3f4f2);p.card=hex(0xffffff);p.ink=hex(0x1b2024);p.dim=hex(0x59646b);p.rule=hex(0xd9ddda);
    p.accent=hex(0x0d6b73);p.onAccent=hex(0xffffff);p.bad=hex(0xa3372f);p.warn=hex(0x7a5200);
    return derive(p);
}
Palette highContrast(const SystemColours& s) {
    Palette p;
    p.bg=s.window;p.card=s.window;p.ink=s.windowText;p.dim=s.windowText;p.rule=s.windowText;
    p.accent=s.highlight;p.onAccent=s.highlightText;p.bad=s.windowText;p.warn=s.windowText;p.ok=s.highlight;
    p.hover=s.buttonFace;p.pressed=s.buttonFace;p.accentHover=s.highlight;p.accentPressed=s.highlight;
    p.selection=s.highlight;p.selectionInk=s.highlightText;p.disabledInk=s.grayText;p.highContrast=true;
    return p;
}

std::vector<Pair> textPairs(const Palette& p) {
    std::vector<Pair> v;
    auto add=[&](const char* name,Rgb text,Rgb surface,double minimum=4.5){v.push_back({name,text,surface,minimum});};
    add("ink on window",p.ink,p.bg);add("ink on card",p.ink,p.card);add("ink on hover",p.ink,p.hover);add("ink on pressed",p.ink,p.pressed);
    add("selection text on selection",p.selectionInk,p.selection);
    add("dim on window",p.dim,p.bg);add("dim on card",p.dim,p.card);add("dim on hover",p.dim,p.hover);
    add("accent on window",p.accent,p.bg);add("accent on card",p.accent,p.card);add("accent on hover",p.accent,p.hover);
    add("bad on window",p.bad,p.bg);add("bad on card",p.bad,p.card);
    add("warn on window",p.warn,p.bg);add("warn on card",p.warn,p.card);
    add("ok on window",p.ok,p.bg);
    add("on-accent on accent",p.onAccent,p.accent);add("on-accent on accent hover",p.onAccent,p.accentHover);add("on-accent on accent pressed",p.onAccent,p.accentPressed);
    add("disabled on card",p.disabledInk,p.card,3.0);add("disabled on window",p.disabledInk,p.bg,3.0);
    add("rule on window (control edge)",p.rule,p.bg,1.2);   // a hairline, not text: it only has to be visible
    return v;
}

int scale(int logical,int dpi) {
    dpi=sanitiseDpi(dpi);
    long long n=(long long)logical*dpi;
    #ifdef MUTANT_THEME_SCALE_TRUNCATE
    long long v=n/StandardDpi;
#else
    long long v=n>=0?(n+StandardDpi/2)/StandardDpi:-((-n+StandardDpi/2)/StandardDpi);
#endif

    return int(v);
}
int unscale(int device,int dpi) {
    dpi=sanitiseDpi(dpi);
    long long n=(long long)device*StandardDpi;
    return int(n>=0?(n+dpi/2)/dpi:-((-n+dpi/2)/dpi));
}
int sanitiseDpi(int dpi){
#ifdef MUTANT_THEME_DPI_GUARD
    return dpi;
#else
    return dpi<48||dpi>960?StandardDpi:dpi;
#endif
}

Tone toneOfStatus(const std::string& text) {
    std::string t;for(char c:text)t+=char(std::tolower(static_cast<unsigned char>(c)));
    auto has=[&](const char* w){return t.find(w)!=std::string::npos;};
#ifdef MUTANT_THEME_TONE
    return Tone::Normal;
#endif
    if(has("cannot")||has("can't")||has("could not")||has("refused")||has("failed")||has("error")||has("unreachable")||has("not reach")||has("damaged")||has("invalid")||has("wrong")||has("is full")||has("not known"))return Tone::Bad;
    if(has("warning")||has("not started")||has("not joined")||has("blocked")||has("not allowed")||has("different version")||has("unknown")||has("old"))return Tone::Warn;
    if(has("ready")||has("connected")||has("started")||has("saved")||has("joined")||has("installed"))return Tone::Good;
    return Tone::Normal;
}

}
