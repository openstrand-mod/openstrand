#pragma once
// What the players say, on the overlay (config `chat`): a line stays for a while where he plays, and while he types himself the last ones are all there.
// Pure: no game and no clock but the caller's (overlay::clock's seconds). chat.h reads and sends the lines, mod_runtime_chat.cpp puts this in the picture.
#include "overlay.h"
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>
namespace mod::chat {
class Feed {
public:
    static constexpr size_t Keep=40,Short=5,Long=9;                                       // lines kept; shown at once in play, and while he types
    void add(std::string name,std::string text,uint32_t color);
    void look(bool shows,double at);                                                      // the picture has room for them now: from here on they count as seen
    bool any(double at) const;                                                            // something to show without his typing
    overlay::Chat picture(bool typing,const std::string& text,size_t left,double at) const;
    std::vector<overlay::Chat::Line> unseen();                                            // those nobody saw, taken out: the picture does not come
private:
    std::deque<overlay::Chat::Line> lines_;
};
}
