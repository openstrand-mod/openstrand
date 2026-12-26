#pragma once
// The crews of a server (docs/reference/features/crews.md): players who belong together, for good. A name, a short mark that stands before each one's name,
// who leads it, who belongs to it and whether anybody may join or has to ask. Pure; the calls and what they bring each week are jobs.cpp's, under its lock.
#include "../common/json.h"
#include <cstdint>
#include <map>
#include <set>
#include <string>
namespace world {
constexpr size_t CrewNameLeast=3,CrewNameMost=24;                              // characters
constexpr size_t CrewsMost=5000,CrewAsksMost=100,CrewInvitesMost=200;          // on one server; waiting for one crew's answer; asked along by one crew
class Crews {
public:
    struct Member { std::string name;int64_t since=0;uint64_t relay=0; };      // since: seconds; his name as it was last heard; his number on the relay
    struct Crew { uint64_t id=0;std::string name,mark,leader;bool open=true;int64_t made=0;std::map<std::string,Member> members;std::map<std::string,Member> asks;std::map<uint64_t,std::string> invites; };   // members, asks: by account; invites: by relay id, who asked him along
    // Each says "" when it is done, else why not, in the player's words.
    std::string make(const std::string& who,uint64_t relay,const std::string& name,const std::string& crew,int64_t now);
    std::string join(const std::string& who,uint64_t relay,const std::string& name,uint64_t crew,int64_t now);   // into an open one, or one that asked him along; a closed one is asked (asks)
    std::string leave(const std::string& who);                                 // who led it hands it to whoever has been in it longest; the last one takes it away
    std::string invite(const std::string& who,uint64_t relay);                 // any member may
    std::string decline(uint64_t relay,uint64_t crew);                         // somebody who was asked along does not come
    std::string answer(const std::string& who,uint64_t relay,bool yes,int64_t now);   // the leader, to somebody who asked
    std::string out(const std::string& who,uint64_t relay);                    // the leader sends somebody away
    std::string open(const std::string& who,bool yes);
    std::string away(uint64_t crew);                                           // the owner of the server takes it away
    void renamed(const std::string& who,const std::string& name);
    const Crew* of(const std::string& who) const;
    const std::map<uint64_t,Crew>& all() const {return crews_;}
    json::Value save() const;
    size_t load(const json::Value&);                                           // how many it could not read
private:
    std::map<uint64_t,Crew> crews_;std::map<std::string,uint64_t> in_;uint64_t next_=1;
    Crew* mine(const std::string& who);
    std::string markFor(const std::string& name) const;
    void drop(uint64_t);
};
}
