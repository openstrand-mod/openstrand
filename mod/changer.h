#pragma once
// One machine that changes (jobs.h Machine::changes): on the road, on giant wheels, on a cushion of air, in the air. A press goes on to the next of those it
// has; the wheels grow and shrink, the wings swing. Jets are there in every shape. Pure; the caller gives machine.h and truckworks.h what comes out.
#include "machine.h"
#include <algorithm>
#include <cmath>
namespace mod::changer {
enum class Shape : uint8_t { Road, Climber, Hover, Wings };
inline const char* name(Shape s){static const char* const n[]={"On the road","Giant wheels","On air","Wings"};return n[size_t(s)];}
struct Has { unsigned parts=0;double wheels=1;bool jets() const {return parts&machine::Jets;} };        // what the job gave it: machine.h parts, and how large its wheels get
inline bool can(const Has& h,Shape s){return s==Shape::Road||(s==Shape::Climber&&std::fabs(h.wheels-1)>.05)||(s==Shape::Hover&&(h.parts&machine::Hover))||(s==Shape::Wings&&(h.parts&machine::Wings));}
constexpr double GrowS=.8;                                  // seconds from its own wheels to the giant ones
class Changer {
public:
    Shape shape() const {return shape_;}
    // In the air it changes only to what holds it there: from wings to the cushion or back to them.
    bool next(const Has& h,bool air){
        for(unsigned k=1;k<4;++k){const auto s=Shape((unsigned(shape_)+k)%4);if(!can(h,s)||(air&&s!=Shape::Wings&&s!=Shape::Hover))continue;shape_=s;return true;}
        return false;}
    void step(double dt,const Has& h){const double to=shape_==Shape::Climber?h.wheels:1,most=std::max(.3,std::fabs(h.wheels-1))*dt/GrowS;wheels_+=std::clamp(to-wheels_,-most,most);}
    double wheels() const {return wheels_;}
    unsigned parts(const Has& h) const {return (h.parts&machine::Jets)|(shape_==Shape::Hover?h.parts&machine::Hover:0u)|(shape_==Shape::Wings?h.parts&machine::Wings:0u);}
    void reset(){shape_=Shape::Road;wheels_=1;}
private:
    Shape shape_=Shape::Road;double wheels_=1;
};
}
