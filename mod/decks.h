#pragma once
// Floors for what the game only ever showed from far away: it has nothing one could stand on or run into. Hidden pieces of road stand in it where its decks and its sides are, and go
// where it goes. Header-only and pure. Measured on the piece itself in the game (2026-12-25, from the free camera).
#include "motion.h"
#include "scenery.h"
#include "scenerykinds.h"
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>
namespace mod::decks {
constexpr const char* Slab="mnmd_road_b006_c002";constexpr double SlabM=20,SlabThick=.5;    // twenty by twenty metres, and flat
struct Place { double ahead,aside,top;int turn=0,tilt=0; };                               // its middle, from the middle of the piece's foot, metres; top: what one stands on
// The freighter, 245 m from stern to bow and 35 across: its deck 24.4 m over its keel, four hatches that stand 2.9 m higher, and its sides below the deck.
inline std::vector<Place> of(const char* kind){
    std::vector<Place> v;if(std::strcmp(kind,"mnmd_ship_p001")!=0)return v;
    for(double x=-106;x<100;x+=19.8)for(double y:{-6.7,6.7})v.push_back({x,y,24.4});
    v.push_back({112,0,24.4});
    for(double x:{-81.2,-40.4,-.5,39.2})for(double e:{-5.,5.})v.push_back({x+e,0,27.3});
    for(double x=-106;x<100;x+=19.8)for(int side:{-1,1})v.push_back({x,side*16.7,14.4,side*-90,90});
    return v;}
inline std::string id(const std::string& piece,size_t n){return piece+"/deck"+std::to_string(n);}
// Where each of them is on the piece, whatever way that stands: with motion::from it goes along.
inline const std::vector<puppet::Transform>& on(const scenerykinds::Kind& k){
    static std::map<std::string,std::vector<puppet::Transform>> known;const auto had=known.find(k.name);if(had!=known.end())return had->second;
    auto& v=known[k.name];const auto* slab=scenerykinds::find(std::string(scenerykinds::Prefix)+Slab);const auto places=of(k.name);if(!slab||places.empty())return v;
    const auto rest=scenery::want("",k,{0,0,0},0).at;
    for(auto& p:places)v.push_back(motion::on(rest,scenery::want("",*slab,{p.aside,p.ahead,p.top-(p.tilt?0:SlabThick)},float(p.turn),0,p.tilt).at));
    return v;}
}
