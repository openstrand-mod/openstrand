// The launcher's look without a window (theme.h): the brand palette is exactly the join page's, every text and
// background pair reaches its contrast, the state colours differ, the scale arithmetic is exact and status text gets its
// tone. MUTANT_THEME_* must fail here.
#include "theme.h"
#include <cmath>
#include <cstdio>
#include "../common/test_support.h"
using namespace launcher::theme;
static bool near(double a,double b,double eps=0.01){return std::fabs(a-b)<=eps;}

static void brand() {
    // docs/join/index.html: dark tokens and light tokens, exactly.
    auto d=dark();
    CHECK(d.bg==hex(0x111517));CHECK(d.card==hex(0x181d20));CHECK(d.ink==hex(0xe7ecea));CHECK(d.dim==hex(0xa4b0b3));
    CHECK(d.rule==hex(0x2b3337));CHECK(d.accent==hex(0x5cc3c9));CHECK(d.onAccent==hex(0x0b1416));CHECK(d.bad==hex(0xec8a80));
    auto l=light();
    CHECK(l.bg==hex(0xf3f4f2));CHECK(l.card==hex(0xffffff));CHECK(l.ink==hex(0x1b2024));CHECK(l.dim==hex(0x59646b));
    CHECK(l.rule==hex(0xd9ddda));CHECK(l.accent==hex(0x0d6b73));CHECK(l.bad==hex(0xa3372f));
    CHECK(packed(hex(0x5cc3c9))==0x5cc3c9);
    // Complete: no colour is left at the default black, and the states differ from the surface they sit on.
    for(const Palette& p:{d,l}) {
        for(Rgb c:{p.bg,p.card,p.ink,p.dim,p.rule,p.accent,p.onAccent,p.bad,p.warn,p.ok,p.hover,p.pressed,p.accentHover,p.accentPressed,p.selection,p.selectionInk,p.disabledInk})
            CHECK(c!=Rgb{});
        CHECK(p.hover!=p.card);CHECK(p.pressed!=p.hover);CHECK(p.accentHover!=p.accent);CHECK(p.accentPressed!=p.accent);CHECK(p.selection!=p.card);
        CHECK(p.ok==p.accent);CHECK(!p.highContrast);
    }
    CHECK(luminance(d.bg)<0.5&&luminance(l.bg)>0.5);   // dark is dark, light is light
}

static void contrastRule() {
    CHECK(near(contrast(Rgb{0,0,0},Rgb{255,255,255}),21.0));
    CHECK(near(contrast(Rgb{255,255,255},Rgb{0,0,0}),21.0));          // symmetric
    CHECK(near(contrast(Rgb{119,119,119},Rgb{255,255,255}),4.48,0.02));   // #777 on white: the well known 4.48
    CHECK(near(contrast(dark().bg,dark().bg),1.0));
    CHECK(near(luminance(Rgb{255,0,0}),0.2126,0.001)&&near(luminance(Rgb{0,255,0}),0.7152,0.001)&&near(luminance(Rgb{0,0,255}),0.0722,0.001));
    CHECK(readableOn(hex(0x5cc3c9))==Rgb{0,0,0});CHECK(readableOn(hex(0x0d6b73))==Rgb{255,255,255});
    CHECK(mix(Rgb{0,0,0},Rgb{200,100,50},50)==Rgb({100,50,25}));CHECK(mix(Rgb{10,20,30},Rgb{90,80,70},0)==Rgb({10,20,30}));CHECK(mix(Rgb{10,20,30},Rgb{90,80,70},100)==Rgb({90,80,70}));
}

static void pairs(const char* name,const Palette& p) {
    auto v=textPairs(p);
    CHECK(v.size()>=18);
    for(auto& x:v) {
        double c=contrast(x.text,x.surface);
        if(c<x.minimum){std::fprintf(stderr,"theme oracle: %s: %s is %.2f:1, needs %.1f:1\n",name,x.name.c_str(),c,x.minimum);++failures;}
    }
}
static void allPairs() {
    pairs("dark",dark());pairs("light",light());
    // High contrast: the system's own pairs. A typical black-on-white and white-on-black scheme.
    pairs("hc black",highContrast({Rgb{0,0,0},Rgb{255,255,255},Rgb{63,242,63},Rgb{26,235,255},Rgb{0,0,0},Rgb{0,0,0},Rgb{255,255,255}}));
    auto hc=highContrast({Rgb{0,0,0},Rgb{255,255,255},Rgb{63,242,63},Rgb{26,235,255},Rgb{0,0,0},Rgb{0,0,0},Rgb{255,255,255}});
    CHECK(hc.highContrast&&hc.bg==Rgb{0,0,0}&&hc.ink==Rgb{255,255,255}&&hc.accent==Rgb{26,235,255}&&hc.onAccent==Rgb{0,0,0}&&hc.disabledInk==Rgb({63,242,63}));
}

static void arithmetic() {
    CHECK(scale(16,96)==16);CHECK(scale(16,120)==20);CHECK(scale(16,144)==24);CHECK(scale(16,192)==32);
    CHECK(scale(15,144)==23);                                         // 22.5 rounds up
    CHECK(scale(13,120)==16);                                         // 16.25
    CHECK(scale(1,144)==2);CHECK(scale(1,96)==1);CHECK(scale(1,48)==1);   // a hairline never vanishes
    CHECK(scale(0,144)==0);CHECK(scale(-3,144)==-5);CHECK(scale(-3,96)==-3);
    CHECK(scale(100,0)==100);CHECK(scale(100,5000)==100);CHECK(scale(100,-1)==100);   // a failed DPI query is the standard
    CHECK(sanitiseDpi(96)==96&&sanitiseDpi(47)==96&&sanitiseDpi(961)==96&&sanitiseDpi(48)==48&&sanitiseDpi(960)==960);
    for(int dpi:{96,120,144,168,192,240}) {
        for(int v=0;v<=400;++v) {
            CHECK(unscale(scale(v,dpi),dpi)==v);                       // the layout can be read back at any standard DPI
            if(v)CHECK(scale(v,dpi)>=scale(v-1,dpi));                 // monotone
        }
    }
    CHECK(unscale(144,144)==96);CHECK(unscale(1,144)==1);CHECK(unscale(0,144)==0);
    // Type and spacing: ascending, sensible, and a row always holds its text at 200 %.
    CHECK(type.caption.px<type.body.px&&type.body.px<type.heading.px&&type.heading.px<type.title.px);
    CHECK(spacing.xs<spacing.s&&spacing.s<spacing.m&&spacing.m<spacing.l&&spacing.l<spacing.xl&&spacing.xl<spacing.xxl);
    for(int dpi:{96,144,192}) {
        // line height of Segoe UI is about 1.36 em; every text row must hold one line at every scale.
        auto line=[&](int px){return scale(px,dpi)*136/100+1;};
        CHECK(scale(sizes.labelRow,dpi)>=line(type.body.px));
        CHECK(scale(sizes.checkRow,dpi)>=line(type.body.px));
        CHECK(scale(sizes.field,dpi)>=line(type.body.px)+scale(2*spacing.xs,dpi));
        CHECK(scale(sizes.button,dpi)>=line(type.body.px)+scale(2*spacing.xs,dpi));
        CHECK(scale(sizes.listRow,dpi)>=line(type.body.px));
        CHECK(scale(sizes.tab,dpi)>=line(type.body.px)+scale(2*spacing.s,dpi));
    }
    CHECK(sizes.primaryButton>sizes.button&&sizes.button>sizes.field-2);
    CHECK(MinWindowWidth<DefaultWindowWidth&&MinWindowHeight<DefaultWindowHeight);
}

static void tones() {
    CHECK(toneOfStatus("Cannot reach the server")==Tone::Bad);
    CHECK(toneOfStatus("The host's save was not used: refused")==Tone::Bad);
    CHECK(toneOfStatus("Server is full")==Tone::Bad);
    CHECK(toneOfStatus("Peer joined: ready")==Tone::Good);
    CHECK(toneOfStatus("Not started: no save was made.")==Tone::Warn&&toneOfStatus("Not joined: you cancelled before the game started.")==Tone::Warn);   // no success, whatever word it ends in
    CHECK(toneOfStatus("Waiting for your friend")==Tone::Normal);
    CHECK(toneOfStatus("")==Tone::Normal);
    CHECK(toneOfStatus("Different version 0.1")==Tone::Warn);
    CHECK(toneOfStatus("CANNOT START")==Tone::Bad);   // case does not matter
}

int main() {
    brand();contrastRule();allPairs();arithmetic();tones();
    if(failures){std::fprintf(stderr,"%d theme checks failed\n",failures);return 1;}
    std::puts("theme: all checks passed");
    return 0;
}
