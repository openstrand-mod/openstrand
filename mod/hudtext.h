#pragma once
// Text rows drawn with the game's own HUD text elements (build 13300582): the production layer over the technique the UI probe
// proved live (uiprobe.h): our own HUDText made with the element factory, listed as a top-level draw item (layer 0: the HUD,
// layer 1: over the pause menu), hidden then shown so its fade is 1, its text set through the game's setter, changed only inside
// the HUD update. A Panel is N such rows at a place; the game gives each row a markup string.
//
// Pure: no game, no clock, no I/O. The game's calls come in as a Backend (the mod's glue, mod_runtime_hudtext.cpp, builds it over
// uiprobe::native; the tests record the calls). What this file decides: where each row sits (layout), how player text becomes safe
// markup (escape, tag names, length), and what a HUD update does (apply: rows made once, text set only when it changed, hidden
// rows hidden, everything rebuilt when the HUD canvas is a new one, an element the game took out of its list dropped).
//
// Threads: want() is called from the game thread, apply() inside the HUD update (any thread the game updates its HUD on); one
// mutex that the game never takes. Nothing touches an element outside apply().
#include "uiprobe.h"
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>
namespace mod::hudtext {
constexpr size_t MaxRows=32;          // rows of one panel
constexpr size_t MaxBlockChars=240;   // one element's text with its markup and <br>s (the wrap test drew about 250 before it cut)
constexpr size_t FallbackLines=8;     // lines one block holds before positions are proven
constexpr size_t MaxRawChars=150;     // one element's text with its markup (about 160 were drawn, longer wrapped or was cut)
constexpr size_t MaxMade=512;         // elements one panel makes in a process (never freed by the game side); rows are reused, so only rebuilds count
// EHUDSnap: the corner or edge of the 1920x1080 canvas the position is counted from.
enum class Anchor:uint32_t {TopLeft=0,TopRight=1,BottomLeft=2,BottomRight=3,Center=4,CenterTop=5,CenterBottom=6,CenterLeft=7,CenterRight=8};
// Where a panel is: row i is at (x, y + i*rowHeight), width wide and rowHeight tall, in canvas pixels (1920x1080).
// blocks 0: one element per row. blocks N>=1: block mode, rows packed into elements with <br> between lines (a line break is
// proven; a second element's position was not): one block until the first element is seen placed (its layout transform is not the
// identity a parentless element gets), then up to N blocks of linesPerBlock rows each, block b at y + b*linesPerBlock*rowHeight.
struct Place {Anchor anchor=Anchor::TopLeft;float x=0,y=0,width=1300,rowHeight=32;int fontSize=26;int layer=0;size_t blocks=0,linesPerBlock=3;};
struct Item {Anchor anchor=Anchor::TopLeft;float x=0,y=0,width=0,height=0;int fontSize=0;int layer=0;};
Item itemFor(const Place&,size_t row);
Item blockItem(const Place&,size_t block,bool multi);   // block mode: the box of block `block`
// The writes that make a constructed HUDTextResource the row's box (after the constructor and the borrowed typeface and style, before
// the factory): reference count, anchor, position, size, font size, word wrap, left aligned.
std::vector<uiprobe::Write> textWrites(const Item&);

// ---- Markup ----
// Player-typed text as safe markup: '<' becomes &lt; (the game's parser reports an unknown tag otherwise), control characters
// become spaces, an unpaired surrogate is dropped. escape(utf8) reads UTF-8 (invalid bytes are dropped).
std::u16string escape(const std::u16string&);
std::u16string escape(const std::string& utf8);
// Tags this layer writes: a colour (<color name=NAME>..</color>), the player's own button glyph (<ds-ficon name=NAME>), an inline
// icon (<icon name=NAME>); NAME is letters, digits and underscores, else the tag is left out.
bool validName(const std::string&);
// One row of text built from parts. Nothing is cut in the middle of a tag: a part that does not fit is cut (plain, with "..") or
// left out, and `truncated()` says so. maxVisible: characters a reader sees; maxRaw: with the markup.
class Line {
public:
    explicit Line(size_t maxVisible=64,size_t maxRaw=MaxRawChars):maxVisible_(maxVisible),maxRaw_(maxRaw<MaxRawChars?maxRaw:MaxRawChars){}
    Line& text(const std::string& utf8);
    Line& text(const std::u16string& utf16);
    Line& colour(const std::string& name,const std::string& utf8);
    Line& glyph(const std::string& name);
    Line& icon(const std::string& name);
    const std::u16string& str() const {return out_;}
    bool truncated() const {return truncated_;}
    size_t visible() const {return visible_;}
private:
    void put(const std::u16string& raw,size_t visible,bool plain);
    std::u16string out_;size_t maxVisible_,maxRaw_,visible_=0;bool truncated_=false;
};

// ---- The game's calls ----
struct Backend {
    std::function<uint64_t(const Item&)> make;                       // a shown, empty element of that box (0: not made)
    std::function<void(uint64_t,const std::u16string&)> setText;
    std::function<void(uint64_t,bool)> show;
    std::function<bool(uint64_t,int layer)> alive;                   // still a draw root of that layer
    std::function<void(uint64_t,int layer)> destroy;                 // hidden and taken out of its draw-root list
    std::function<bool(uint64_t)> placed;                            // the element's layout ran (block mode; null: taken as not)
};
struct Stats {uint64_t multi=0;uint64_t made=0,sets=0,shows=0,hides=0,rebuilds=0,gone=0,refused=0,applies=0;};
class Panel {
public:
    Panel(Place place,size_t rows,Backend backend);
    // The text of every row, empty (or missing) for a row that is hidden. Any thread; taken at the next apply(). Rows beyond the
    // panel's are dropped; a row over MaxRawChars is cut.
    void want(std::vector<std::u16string> rows);
    // Inside the HUD update, with that update's canvas (0: none yet).
    void apply(uint64_t canvas);
    // Any thread: the panel moves to y and its elements are taken out and made again at the next apply() (a new add to the draw list;
    // the pause menu draws over elements that were added before it opened). The proven placement (multi-block) is kept.
    void replace(float y);
    // Inside the HUD update (module unload, a new world): every element hidden and out of its list.
    void clear();
    Stats stats() const;
    // What the elements hold now (the last text each row was given, "" when hidden), for the status and the tests.
    std::vector<std::u16string> shown() const;
    const Place& place() const {return place_;}
    uint64_t canvas() const;
private:
    struct Row {uint64_t el=0;std::u16string text;bool shown=false;unsigned age=0;};
    std::vector<std::u16string> blocksLocked() const;
    Place place_;Backend be_;mutable std::mutex m_;std::vector<Row> rows_;std::vector<std::u16string> wanted_;uint64_t canvas_=0;Stats stats_;bool multi_=false,rebuild_=false;size_t maxRows_=0;
};
}
