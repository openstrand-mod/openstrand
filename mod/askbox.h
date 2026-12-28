#pragma once
// A question to the player on a card of the overlay (docs/reference/features/overlay.md "Questions"), in the look of the mod's other cards, where the
// game's common dialogue asked before. Whoever asks does not know which of the two it is: the mod's pages go through dialog.h's Api and the story's
// questions through storydialog.h's Port, and both are handed here to one Box, with the game's dialogue for where the overlay cannot draw.
// Pure: the keys, the pointer and the drawing are the runtime's (mod_runtime_askbox.cpp).
#include "dialog.h"
#include "overlay.h"
#include "storydialog.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>
namespace mod::askbox {
enum class Key : uint8_t { Up,Down,Enter,Back };
enum class Whose : uint8_t { None,Page,Story };
constexpr uint64_t QuietMs=450;       // so long nothing he presses answers: he was running as it came, and the key was meant for that
constexpr uint64_t UnseenMs=2000;     // not drawn so long, where it could be: the overlay cannot, and the game's dialogue asks from then on
constexpr uint64_t NativeMs=300000;   // for so long
// "Agree? (45 s)": the seconds are drawn by themselves. The first of several lines is what it is about.
struct Parts { std::string head,text,left; };
Parts parts(const std::string&);
class Box {
public:
    void ask(Whose,std::string text,std::vector<std::string> rows,size_t start,uint64_t now);
    void retext(std::string text){text_=std::move(text);}
    void close(){up_=false;}                                 // taken back by whoever asked: no answer
    bool up() const {return up_;}
    bool of(Whose w) const {return whose_==w;}
    bool key(Key,uint64_t now);                              // whether anything changed
    bool pick(size_t row,uint64_t now);                      // a click on it, or its number
    bool over(size_t row);                                   // the pointer is on it
    void hands(bool pad){pad_=pad;}
    void drawn(bool here,bool yes,uint64_t now);             // every tick: whether it can be there now, and whether the overlay draws it
    bool native(uint64_t now) const {return now<nativeTill_;}   // the game's dialogue has to do it
    bool seen() const {return seen_;}                        // it was on the screen
    int chosen() const {return chosen_;}                     // the row he answered with; -1 none
    bool cancelled() const {return cancelled_;}              // he backed out
    unsigned take();                                         // dialog.h's: the row once, Dismissed, NoAnswer
    size_t rows() const {return rows_.size();}
    overlay::Question picture() const;
private:
    Whose whose_=Whose::None;std::string text_;std::vector<std::string> rows_;size_t row_=0;uint64_t askedAt_=0,nativeTill_=0;
    bool up_=false,seen_=false,pad_=false,cancelled_=false,given_=false;int chosen_=-1;
};
struct Way { std::function<bool()> able,here;std::function<uint64_t()> now; };   // able: the overlay can draw at all; here: a card can be there now, else a question waits
// The mod's pages: on the card where that can be drawn, else as before. native: empty where this game has no dialogue of ours.
dialog::Api over(dialog::Api native,std::shared_ptr<Box>,Way);
// The same for the story's questions. native: none where this game has no such dialogue.
std::unique_ptr<storydialog::Port> over(std::unique_ptr<storydialog::Port> native,std::shared_ptr<Box>,Way);
}
