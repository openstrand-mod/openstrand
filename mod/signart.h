#pragma once
// How a sign of a job looks (signkinds.h) in the picture over the game (overlay.h). Header-only and pure.
#include "overlay.h"
#include "signkinds.h"
namespace mod::signart {
// at: under the middle of its lowest line, game axes (east, north, up).
inline overlay::Sign of(const signkinds::Sign& s,const overlay::Vec3& at,double yaw){
    overlay::Sign o;o.at=at;o.yaw=yaw;o.look=uint8_t(s.look);o.turns=s.turns||s.look==signkinds::Look::Arrow;o.color=signkinds::Tints[s.tint<sizeof signkinds::Tints/sizeof *signkinds::Tints?s.tint:0].color;o.letter=float(s.size)*.1f;o.lines=signkinds::lines(s.text);return o;}
// How high it is in all, metres: its middle is where it is pointed at.
inline double high(const signkinds::Sign& s){const double l=s.size*.1;return l/.7*1.2*double(signkinds::lines(s.text).size())+(s.look==signkinds::Look::Arrow?l*.8*2.6:0);}
}
