#pragma once
// What became of pressing Play (docs/launcher.md), until the game runs with OpenStrand in it. The store starts the game, and the game loads OpenStrand:
// either can fail without a word, and the player sits before a launcher that says all is well. Pure: the window looks for the game and its logs.
#include <cstdint>
#include <string>
#include <utility>
namespace launcher::startwatch {
constexpr int64_t SlowS=50,NeverS=240;                 // so long without the game: something waits for the player; it is not coming
constexpr int64_t LoadS=45;                            // so long with the game but nothing of OpenStrand in it
constexpr int64_t TicketS=115;                         // the start is only good for two minutes (launch_win.h ticket): a game that comes later is the ordinary one
struct Facts { int64_t now=0;bool game=false,loaded=false; };   // now: seconds; loaded: OpenStrand wrote a log in the game since the start
class Watch {
public:
    enum class Is : uint8_t { Off,Waits,Slow,Never,Runs,Late,Missing,Closed,Loaded };
    void begin(int64_t now,std::string store){*this=Watch();at_=now;store_=std::move(store);is_=Is::Waits;}
    void stop(){is_=Is::Off;}
    Is is() const {return is_;}
    bool looks() const {return is_!=Is::Off&&is_!=Is::Loaded;}      // it still wants to be told the facts
    // One look. True when it says something else now.
    bool step(const Facts& f){
        if(!looks())return false;
        const Is was=is_;
        if(f.loaded&&(f.game||game_))is_=Is::Loaded;
        else if(f.game){if(!game_)game_=f.now;const bool late=game_-at_>=TicketS;is_=late?Is::Late:f.now-game_>=LoadS?Is::Missing:Is::Runs;}
        else if(game_)is_=Is::Closed;
        else is_=f.now-at_>=NeverS?Is::Never:f.now-at_>=SlowS?Is::Slow:Is::Waits;
        return is_!=was;}
    // What the player should know; empty while all goes as it should.
    std::string says() const {
        switch(is_){
            case Is::Slow:return store_+" has not started the game yet. Look at its window: it may be updating the game, copying saves from the cloud, or waiting for an answer from you.";
            case Is::Never:return "The game did not start. Start it once from "+store_+" by itself, to see that it runs, and close it again. Then press Play here.";
            case Is::Late:return "The game took more than two minutes to start, so it runs as the ordinary game, without OpenStrand. Close it and press Play again.";
            case Is::Missing:return "The game runs, but without OpenStrand. Close it and press Play again. If that does not help, a virus scanner may have removed OpenStrand's file from the game's folder: run Setup again, which puts it back.";
            default:return {};}}
    const char* word() const {static const char* const w[]={"off","waiting","slow","did not start","running","started too late","runs without OpenStrand","closed before OpenStrand was in it","loaded"};return w[size_t(is_)];}   // for the launcher's log
private:
    int64_t at_=0,game_=0;std::string store_;Is is_=Is::Off;
};
}
