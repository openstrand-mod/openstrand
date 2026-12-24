#pragma once
// The tar that rises, as it is seen (jobs.h Tar, docs/design/wild.md): a sheet of the game's own flat pieces of tar round the player, each drawn several
// times its size. The pieces lie on a grid of the world, so the sheet stands still under him while he walks and only its far edge is laid anew. Pure.
#include <array>
#include <cmath>
#include <string>
#include <vector>
namespace mod::tarsheet {
constexpr const char* Piece="natr_tarr_b004_c001";
constexpr double Wide=8,Deep=5.4,Scale=6,Over=.6;       // of the piece as it is made, metres; how large it is drawn; how far two of them lie over each other
constexpr int Half=2,Side=2*Half+1;                     // so many to each side of the one he is over
struct Tile { std::string id;std::array<double,3> at{}; };
inline std::vector<Tile> tiles(double x,double y,double level){
    const double w=Wide*Scale-Over,d=Deep*Scale-Over;const long i0=std::lround(x/w),j0=std::lround(y/d);std::vector<Tile> v;
    const auto part=[](long n){return std::to_string(((n%Side)+Side)%Side);};
    // Every other one a hair lower: two that lie over each other do not flicker.
    for(long i=i0-Half;i<=i0+Half;++i)for(long j=j0-Half;j<=j0+Half;++j)v.push_back({"tar/"+part(i)+part(j),{double(i)*w,double(j)*d,level-(((i+j)%2)?.03:0)}});
    return v;}
}
