#include "walk.h"
#include <algorithm>
#include <cstdlib>
#include <sstream>
#include <stdexcept>
namespace mod::walk {
namespace {
// Position just after `"key"` and its colon (whitespace allowed around the colon), or npos.
size_t value(const std::string& line,const char* key,size_t from=0){
    auto k=line.find(std::string("\"")+key+"\"",from);if(k==std::string::npos)return k;
    k+=std::char_traits<char>::length(key)+2;while(k<line.size()&&(line[k]==' '||line[k]=='\t'))++k;
    if(k>=line.size()||line[k]!=':')return std::string::npos;
    ++k;while(k<line.size()&&(line[k]==' '||line[k]=='\t'))++k;return k;
}
bool number(const std::string& line,const char* key,double& out){
    auto k=value(line,key);if(k==std::string::npos)return false;
    const char* s=line.c_str()+k;char* e=nullptr;out=std::strtod(s,&e);
    return e!=s&&std::isfinite(out);
}
}
std::vector<Sample> parseRecording(const std::string& text){
    std::vector<Sample> out;std::istringstream in(text);std::string line;double t0=-1;
    while(std::getline(in,line)){
        auto l=value(line,"local");if(l==std::string::npos||line[l]!='{')continue;
        auto end=line.find('}',l);if(end==std::string::npos)continue;
        auto local=line.substr(l,end-l);
        auto av=value(local,"available");if(av==std::string::npos||local.compare(av,4,"true"))continue;
        double t,x,y,z,yaw;
        if(!number(line,"t_us",t)||!number(local,"x",x)||!number(local,"y",y)||!number(local,"z",z)||!number(local,"yaw_deg",yaw))continue;
        if(t0<0)t0=t;
        if(!out.empty()&&(t-t0)/1000<=out.back().t)continue;   // time must advance
        out.push_back({(t-t0)/1000,{x,y,z},yaw*Pi/180});
    }
    return out;
}
std::vector<std::pair<double,ds::Animation>> parseAnimations(const std::string& text){
    std::vector<std::pair<double,ds::Animation>> out;std::istringstream in(text);std::string line;double t0=-1;
    auto nib=[](char c)->int{return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;};
    while(std::getline(in,line)){
        double t;if(!number(line,"t_us",t))continue;
        auto l=value(line,"local");
        if(l!=std::string::npos&&line[l]=='{'){auto end=line.find('}',l);if(end==std::string::npos)continue;
            auto local=line.substr(l,end-l);auto av=value(local,"available");
            if(t0<0&&av!=std::string::npos&&!local.compare(av,4,"true"))t0=t;continue;}
        auto a=value(line,"animation");if(a==std::string::npos||line[a]!='"'||t0<0)continue;
        auto end=line.find('"',a+1);if(end==std::string::npos||(end-a-1)%2)continue;
        std::vector<uint8_t> pay;bool ok=true;
        for(size_t i=a+1;i+1<end;i+=2){int hi=nib(line[i]),lo=nib(line[i+1]);if(hi<0||lo<0){ok=false;break;}pay.push_back(uint8_t(hi*16+lo));}
        ds::Animation x;if(ok&&ds::decodeAnimationPayload(pay.data(),pay.size(),x))out.push_back({(t-t0)/1000,x});
    }
    return out;
}
ds::State Replay::at(double ms,const std::array<double,3>& origin) const {
    ds::State s{};if(samples_.empty())return s;
    double span=samples_.back().t;double t=span>0?std::fmod(std::max(ms,0.),span):0;
    size_t i=1;while(i<samples_.size()-1&&samples_[i].t<t)++i;
    auto& a=samples_[i-1];auto& b=samples_[i];double f=b.t>a.t?(t-a.t)/(b.t-a.t):0;
    auto& o=samples_.front().position;
    for(int k=0;k<3;++k)s.position[k]=origin[k]+a.position[k]+(b.position[k]-a.position[k])*f-o[k];
    double dt=(b.t-a.t)/1000;
    if(dt>0)for(int k=0;k<3;++k)s.velocity[k]=(b.position[k]-a.position[k])/dt;
    double dy=std::remainder(b.yaw-a.yaw,2*Pi);s.yaw=std::remainder(a.yaw+dy*f,2*Pi);
    if(std::hypot(s.velocity[0],s.velocity[2])>Run+.1)s.flags|=ds::Sprint;
    return s;
}
long AnimationCursor::due(const std::vector<std::pair<double,ds::Animation>>& samples,double ms,double span){
    if(samples.empty()||!(span>0)||!(ms>=0))return -1;
    double turn=std::floor(ms/span),t=ms-turn*span;
    if(turn!=loop){loop=turn;at=-1;}
    long i=at;while(i+1<long(samples.size())&&samples[size_t(i+1)].first<=t)++i;
#ifndef MUTANT_WALK_CURSOR_ONCE
    return i>at?i:-1;
#else
    return i;
#endif
}
ds::Animation controlsOnly(const ds::Animation& a){
#ifndef MUTANT_WALK_CONTROLS_ONLY
    ds::Animation x;x.held=a.held;x.rose=a.rose;x.floats=a.floats;return x;
#else
    return a;
#endif
}
ds::Animation controlsAndPose(const ds::Animation& a){
    auto x=controlsOnly(a);
#ifndef MUTANT_WALK_POSE_DROPPED
    x.pose=a.pose;
#endif
    return x;
}
ds::State CircleWalker::step(double speed,double dt){
    if(!(radius_>0)||!(speed>0)||!std::isfinite(speed))speed=0;
    if(!(dt>0)||!std::isfinite(dt))dt=0;
#ifndef MUTANT_WALK_CIRCLE_SPEED
    double v=speed;
#else
    double v=speed>0?Walk:0;
#endif
    if(v>0){angle_=std::remainder(angle_+v/radius_*dt,2*Pi);walked_+=v*dt;}
    double sn=std::sin(angle_),cs=std::cos(angle_);
    ds::State s;s.position={centre_[0]+radius_*sn,centre_[1],centre_[2]+radius_*cs};
    if(v>0){s.velocity={v*cs,0,-v*sn};yaw_=std::atan2(cs,-sn);if(v>Run+.1)s.flags|=ds::Sprint;}
    s.yaw=yaw_;
    return s;
}
}
