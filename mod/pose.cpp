#include "pose.h"
#include <cmath>
namespace mod {
Pose PoseReader::read() const {   // nothing is read through an unvalidated sampler
    return read(sampler_.signatures.size()==6?localplayer::resolve(sampler_):localplayer::Local{});}
Pose PoseReader::read(const localplayer::Local& local) const {
    namespace g=game;
    Pose p;
    auto fail=[&](const char* reason){p.available=false;p.coherent=false;p.reason=reason;return p;};
    const auto& s=sampler_;
    if(s.signatures.size()!=6) return fail("sampler not validated");
    if(!local.found()) return fail(local.reason);
    const auto* human=local.flags;
    if(human[0]!=1||human[1]!=0) return fail("not local human");
    const uint64_t entity=local.entity;
    if(!entity) return fail("entity null");
    if(!s.read(entity+g::Entity::Position,p.position.data(),24)) return fail("pose unreadable");
    if(!s.read(entity+g::Entity::Rotation,p.rotation.data(),36)) return fail("pose unreadable");
    for(double v:p.position) if(!std::isfinite(v)) return fail("non-finite pose");
    for(float v:p.rotation) if(!std::isfinite(v)) return fail("non-finite pose");
    // Chain recheck after the copy: a changed pointer means the values may belong to another or a freed object.
    if(!localplayer::same(s,local)) return fail("incoherent chain");
    p.available=true;p.coherent=true;p.reason="";
    return p;
}
}
