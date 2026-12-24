#pragma once
// What the runtime parts read of a body's model (runtime_*.cpp): its SkinnedModel, its skeleton, the names of its joints and how they lie now. Game thread, each read checked.
#include "charbody.h"
#include "charfit.h"
#include "discovery.h"
#include "gamelayout.h"
#include <cstdint>
#include <string>
#include <vector>
namespace mod::bodymodel {
inline bool pointer(const discovery::Sampler& s,uint64_t at,uint64_t& v){return at&&at<0x800000000000ULL&&s.read(at,&v,8);}
// joints: the current pose record (12 floats a joint: rotation, translation, scale), when it is asked for.
inline bool of(const discovery::Sampler& s,uint64_t entity,uint64_t& model,uint64_t& skeleton,uint64_t* joints=nullptr){
    int32_t k=0;model=skeleton=0;
    if(!entity||!pointer(s,entity+game::Entity::Model,model)||!model||!s.read(model+game::SkinnedModel::PoseIndex,&k,4)||k<0||k>1||!pointer(s,model+game::SkinnedModel::skeletonOf(k),skeleton)||!skeleton)return false;
    return !joints||(pointer(s,model+game::SkinnedModel::jointsOf(k),*joints)&&*joints);}
inline bool names(const discovery::Sampler& s,uint64_t skeleton,uint16_t joints,std::vector<std::string>& out){
    uint64_t list=0;out.clear();if(!pointer(s,skeleton+game::Skeleton::Joints,list)||!list)return false;
    for(uint16_t j=0;j<joints;++j){uint64_t at=0;char text[charbody::MaxName+1]{};if(!pointer(s,list+charbody::JointStride*j,at)||!s.read(at,text,charbody::MaxName))return false;out.push_back(text);}
    return true;}
inline bool frame(const discovery::Sampler& s,uint64_t model,uint16_t joints,charfit::Frame& out){
    uint64_t b=0;int32_t k=0;if(!model||!s.read(model+game::SkinnedModel::PoseIndex,&k,4)||k<0||k>1||!pointer(s,model+game::SkinnedModel::jointsOf(k),b)||!b)return false;
    std::vector<float> r(size_t(joints)*12);if(!s.read(b,r.data(),r.size()*sizeof(float)))return false;
    out.assign(joints,charfit::Joint{});for(size_t j=0;j<joints;++j){const float* x=&r[12*j];out[j].q={x[0],x[1],x[2],x[3]};out[j].t={x[4],x[5],x[6]};out[j].s={x[8],x[9],x[10]};}
    return true;}
}
