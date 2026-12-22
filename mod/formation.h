#pragma once
// Where the members of a group stand around its point: the one rule for every kind, in every game of a convoy and in the
// Strandbox's picture. ring: on a circle of `spread` metres; line and grid: `spread` metres apart, square to the way the
// group faces; scatter: all over a circle of `spread` metres, evenly and the same each time. Game axes: x east, y north;
// yaw in degrees from north, clockwise (as the Strandbox draws a front).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
namespace mod::formation {
constexpr double Pi=3.14159265358979323846,ApartMin=1;   // a line of no spread is still a line
inline std::vector<std::array<double,2>> offsets(uint32_t count,double spread,const std::string& how={},double yaw=0){
    std::vector<std::array<double,2>> v;if(count<2){v.assign(count,{0,0});return v;}
    const double a=yaw*Pi/180,s=std::sin(a),c=std::cos(a);auto put=[&](double right,double ahead){v.push_back({right*c+ahead*s,ahead*c-right*s});};
    if(how=="line"||how=="grid"){
        const double gap=std::max(spread,ApartMin);const uint32_t wide=how=="line"?count:uint32_t(std::ceil(std::sqrt(double(count)))),rows=(count+wide-1)/wide;
        for(uint32_t i=0;i<count;++i){const uint32_t row=i/wide,here=std::min(wide,count-row*wide);
            put((double(i%wide)-double(here-1)/2)*gap,(double(rows-1)/2-double(row))*gap);}   // a short last row stands in the middle
        return v;}
    if(how=="scatter"){for(uint32_t i=0;i<count;++i){const double t=double(i)*2.39996322972865332,r=spread*std::sqrt((double(i)+.5)/double(count));put(r*std::sin(t),r*std::cos(t));}return v;}
    for(uint32_t i=0;i<count;++i){const double t=2*Pi*double(i)/double(count);v.push_back({spread*std::cos(t),spread*std::sin(t)});}
    return v;
}
}
