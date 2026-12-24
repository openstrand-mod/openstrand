#include "drivewire.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
namespace mod::drivewire {
namespace {
void putF(std::vector<uint8_t>& b,size_t at,float v){std::memcpy(&b[at],&v,4);}
float getF(const uint8_t* b,size_t at){float v;std::memcpy(&v,b+at,4);return v;}
}
std::vector<uint8_t> encode(const Frame& f){
    if(f.kind<1||f.kind>2)throw std::invalid_argument("drive frame: kind");
    std::vector<uint8_t> b(Size,0);
    b[0]=Version;b[1]=f.kind;b[2]=uint8_t((f.inputs.valid?1:0)|(f.haveBody?2:0));
    for(int i=0;i<4;++i)b[4+size_t(i)]=uint8_t(f.clock>>(8*i));
    if(f.inputs.valid)std::memcpy(&b[8],f.inputs.bytes.data(),drivefollow::InputBytes);
    if(f.haveBody)for(size_t i=0;i<3;++i){
        if(!std::isfinite(f.vel[i])||!std::isfinite(f.ang[i]))throw std::invalid_argument("drive frame: not finite");
        putF(b,56+4*i,f.vel[i]);putF(b,68+4*i,f.ang[i]);}
    const auto part=[](double v){return uint8_t(std::lround(std::clamp(std::isfinite(v)?v:0.,0.,1.)*15));};
    b[80]=uint8_t(f.extra.parts&PartsMask);b[81]=std::clamp(f.extra.wheels,WheelsLeast,WheelsMost);b[82]=std::min(f.extra.wagons,WagonsMost);b[83]=uint8_t(part(f.extra.wings)<<4|part(f.extra.flame));
    return b;
}
std::optional<Frame> decode(const uint8_t* b,size_t n){
#ifndef MUTANT_DRIVEWIRE_SIZE
    if(!b||n!=Size)return std::nullopt;
#else
    if(!b||n<Size)return std::nullopt;
#endif
#ifndef MUTANT_DRIVEWIRE_VERSION
    if(b[0]!=Version)return std::nullopt;
#endif
    if(b[1]<1||b[1]>2||b[3]!=0||(b[2]&~3u))return std::nullopt;
#ifndef MUTANT_DRIVEWIRE_EXTRA
    if((b[80]&~PartsMask)||b[81]<WheelsLeast||b[81]>WheelsMost||b[82]>WagonsMost)return std::nullopt;
#endif
    Frame f;f.kind=b[1];f.clock=uint32_t(b[4])|uint32_t(b[5])<<8|uint32_t(b[6])<<16|uint32_t(b[7])<<24;
    if(b[2]&1){std::memcpy(f.inputs.bytes.data(),b+8,drivefollow::InputBytes);f.inputs.valid=true;
#ifndef MUTANT_DRIVEWIRE_INPUTS
        if(!drivefollow::inputsOk(f.inputs))return std::nullopt;
#endif
    }
    if(b[2]&2){f.haveBody=true;
        for(size_t i=0;i<3;++i){f.vel[i]=getF(b,56+4*i);f.ang[i]=getF(b,68+4*i);
#ifndef MUTANT_DRIVEWIRE_RANGE
            if(!std::isfinite(f.vel[i])||!std::isfinite(f.ang[i])||std::fabs(f.vel[i])>MaxSpeed||std::fabs(f.ang[i])>MaxTurn)return std::nullopt;
#endif
        }}
    f.extra.parts=b[80];f.extra.wheels=b[81];f.extra.wagons=b[82];f.extra.wings=(b[83]>>4)/15.;f.extra.flame=(b[83]&15)/15.;
#ifndef MUTANT_DRIVEWIRE_PLAIN
    if(!f.extra.parts&&std::sqrt(double(f.vel[0])*f.vel[0]+double(f.vel[1])*f.vel[1]+double(f.vel[2])*f.vel[2])>PlainSpeed)return std::nullopt;
#endif
    return f;
}
}
