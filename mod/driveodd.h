#pragma once
// For the log: inputs the game gave his vehicle that cannot be said as they are (drivefollow.h saneInputs), the numbers and then the flags.
#include "drivenative.h"
#include <cstring>
#include <sstream>
#include <string>
namespace mod::drivenative {
inline std::string oddLine(const Own& own){
    std::ostringstream o;o<<"VEHICLE-DRIVE odd inputs:";for(size_t i=0;i<44;i+=4){float v;std::memcpy(&v,own.given.data()+i,4);o<<" "<<v;}
    o<<" |";for(size_t i=44;i<48;++i)o<<" "<<int(own.given[i]);o<<"\n";return o.str();}
}
