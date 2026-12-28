#pragma once
// Text chat between the players on a server (config `chat`). The lines travel through the server (GET and POST
// .../coop/chat with this player's notice token; ../world/README.md, "Text chat"), on a thread of their own, and arrive in
// the game's own info log as "Name: text". Y in the world starts typing: what is typed shows on the game's common telop;
// Enter sends it, Esc drops it. While typing the keyboard is taken from the game, so the porter does not walk off; keys
// already held are still released to it.
#include "colours.h"
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>
namespace mod::chat {
constexpr unsigned Key=0x59;            // Y: free in the supported build's recorded default bindings
constexpr unsigned EnterKey=0x0d;       // Enter starts a line too, as in most online games: only when no list or dialogue took an Enter just before
constexpr uint64_t EnterQuietMs=600;
constexpr size_t MaxChars=160;          // the server's limit on a line
constexpr uint64_t PollMs=2000,BackoffMs=15000,MaxWaitMs=10000;
inline const char16_t* const Title=u"Say (Enter sends, Esc cancels)";
// Up..PageDown: the arrow and page keys, for the debug menu (debugmenu.h), which takes the keyboard the same way; chat skips them.
struct Press {enum Kind:uint8_t {Char,Back,Enter,Escape,Up,Down,Left,Right,PageUp,PageDown,Delete} kind=Char;char16_t ch=0;};
// What is being typed. UTF-16 units; a surrogate pair is removed whole.
class Composer {
public:
    void clear(){text_.clear();}
    bool type(char16_t);                // false: not taken (a control character, or the line is full)
    void back();
    const std::u16string& text() const {return text_;}
    std::string whole() const;          // as it is typed
    std::string utf8() const;           // trimmed of spaces at both ends
private:
    std::u16string text_;
};
struct Line {std::string name,text;int colour=-1;uint64_t from=0;};   // from: the player's number, 0 not said
struct Answer {bool read=false,on=false,quick=false;std::string next;uint64_t waitMs=0;std::vector<Line> lines;};   // waitMs: how long the server asks a game to leave between reads
Answer parse(const std::string& body);  // never throws
uint64_t pollAfter(uint64_t own,uint64_t server);   // the longer of the two, the server's at most MaxWaitMs
std::string sayBody(const std::string& utf8);   // the JSON of one line
std::u16string shown(const Line&);      // "Name: text" for the info log
// What a refused line tells the player ("" when it went through). status 0: no answer.
std::u16string refusal(int status,const std::string& body);
struct Result {int status=0;std::string body;};
// The reads and the sends, on their own thread (never the game's). get and post are the server in the mod, a test's in a test.
class Link {
public:
    using Get=std::function<Result(const std::string& since)>;
    using Post=std::function<Result(const std::string& body)>;
    using Schedule=std::function<uint64_t(bool good,unsigned& failures)>;
    Link(Get get,Post post,Schedule schedule={});
    ~Link();
    void say(const std::string& utf8);
    std::vector<colours::Text> takeColoured();
    void quiet(std::set<uint64_t>);                 // lines of these players are left out (quietlist.h)
    std::vector<std::u16string> take();  // lines for the info log, in order
    struct Counters {unsigned reads=0,sent=0,refused=0,received=0;bool on=false,quick=false;};
    Counters counters() const;
private:
    void run();
    Get get_;Post post_;Schedule schedule_;mutable std::mutex lock_;std::condition_variable wake_;bool stop_=false;
    std::deque<std::string> out_;std::deque<colours::Text> in_;std::set<uint64_t> quiet_;Counters counters_;std::string next_;std::thread thread_;
};
uint64_t delayAfter(bool good,unsigned& failures);
struct Hud {
    std::function<bool(const std::u16string& title,const std::u16string& text)> show;   // false: no HUD now
    std::function<void()> hide;
};
struct Keyboard {
    std::function<bool()> take;                       // the keys are the mod's from now on; false: could not
    std::function<void()> give;                       // back to the game
    std::function<std::vector<Press>()> presses;      // typed since the last call
};
// The typing itself, on the game thread.
class Box {
public:
    Box(Hud hud,Keyboard keys,std::function<void(const std::string&)> send,std::function<void(const std::string&)> log):hud_(std::move(hud)),keys_(std::move(keys)),send_(std::move(send)),log_(std::move(log)) {}
    // pressed: the chat key went down; held: it, Enter or Esc is still down; allowed: in the world, no game event, no menu or dialogue up.
    void tick(bool pressed,bool held,bool allowed,const std::vector<Press>& extra={});
    void close();
    bool typing() const {return typing_;}
    const Composer& line() const {return text_;}
private:
    void draw();void end();
    Hud hud_;Keyboard keys_;std::function<void(const std::string&)> send_,log_;Composer text_;bool typing_=false,waitRelease_=false,giving_=false;
};
Keyboard nativeKeyboard();
}
