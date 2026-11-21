// Death animation & respawn lifecycle for other players (death_pose.h), game-free.
#include "death_pose.h"
#include <cmath>
#include <cstdio>
#include <vector>
using namespace mod::deathpose;
using mod::others::Plan;using mod::others::Shown;
unsigned failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"death_pose oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)
namespace {
Shown makePlayer(uint64_t id,std::array<double,3> pos,bool down,bool visible=true,uint8_t vehicle=0){
    Shown v;v.id=id;v.connected=visible;v.visible=visible;v.render.visible=visible;
    v.render.state.position=pos;v.render.state.yaw=0.4;
    if(down)v.render.state.flags=ds::Down;
    if(vehicle){v.render.state.flags|=ds::Vehicle;v.render.state.vehicle=vehicle;}
    return v;
}
double dot3(const float* a,const float* b){return double(a[0])*b[0]+double(a[1])*b[1]+double(a[2])*b[2];}
double det3(const std::array<float,9>& r){
    return double(r[0])*(r[4]*r[8]-r[5]*r[7])-double(r[1])*(r[3]*r[8]-r[5]*r[6])+double(r[2])*(r[3]*r[7]-r[4]*r[6]);
}
void geometry(){
    auto up=mod::puppet::fromState({10,2,20},0.7);
    auto a0=laidProgress(up,0.0);
    auto aMid=laidProgress(up,0.6);
    auto a1=laidProgress(up,1.0);
    auto flat=mod::puppet::laidDown(up);
    CHECK(std::fabs(a0.position[2]-up.position[2])<1e-9);
    CHECK(std::fabs(a0.rotation[8]-1.0f)<1e-6);
    CHECK(std::fabs(a1.position[2]-flat.position[2])<1e-9);
    for(int i=0;i<9;++i)CHECK(std::fabs(a1.rotation[i]-flat.rotation[i])<1e-5);
    // Mid-collapse: pitched partway back, lifted partway up, orthonormal right-handed rotation.
    CHECK(aMid.position[2]>up.position[2]+0.02&&aMid.position[2]<flat.position[2]-0.02);
    CHECK(aMid.rotation[5]>0.2f&&aMid.rotation[5]<0.9f);   // forward.z rising toward +1
    CHECK(aMid.rotation[8]>0.2f&&aMid.rotation[8]<0.95f);  // up.z falling toward 0
    for(double p:{-1.,0.,0.25,0.5,0.75,1.,2.,double(NAN)}){
        auto t=laidProgress(up,p);
        CHECK(std::fabs(dot3(&t.rotation[0],&t.rotation[0])-1.0)<1e-5);
        CHECK(std::fabs(dot3(&t.rotation[3],&t.rotation[3])-1.0)<1e-5);
        CHECK(std::fabs(dot3(&t.rotation[6],&t.rotation[6])-1.0)<1e-5);
        CHECK(std::fabs(dot3(&t.rotation[0],&t.rotation[3]))<1e-5);
        CHECK(std::fabs(dot3(&t.rotation[3],&t.rotation[6]))<1e-5);
        CHECK(std::fabs(det3(t.rotation)-1.0)<1e-5);
    }
}
void lifecycle(){
    Tracker tr;Plan p;std::vector<std::pair<uint64_t,Stage>> log;
    auto record=[&](uint64_t id,Stage s){log.push_back({id,s});};
    // Alive first.
    auto alive=makePlayer(7,{10,2,20},false);
    mod::others::plan({alive},true,true,true,p);tr.apply({alive},true,true,1000,p,record);
    CHECK(tr.stage(7)==Stage::Alive&&p.wants[0].goal&&p.wants[0].actions==0&&tr.collapses()==0&&tr.respawns()==0);
    // Down rises: enters Collapsing with DeadPoseBit | DeadCollapseBit, upright during initial delay.
    auto dead=makePlayer(7,{10,2,20},true);
    mod::others::plan({dead},true,true,true,p);tr.apply({dead},true,true,2000,p,record);
    CHECK(tr.stage(7)==Stage::Collapsing&&tr.collapses()==1);
    CHECK(p.wants[0].goal&&p.wants[0].actions==(mod::puppet::DeadPoseBit|mod::puppet::DeadCollapseBit)&&p.wants[0].speed==0&&!p.wants[0].sample);
    CHECK(std::fabs(p.wants[0].goal->position[2]-2.0)<1e-6&&std::fabs(p.wants[0].goal->rotation[8]-1.0f)<1e-5);
    // Mid-collapse (750 ms in), even if dying player's presence moves away: body stays anchored at death spot and pitches down.
    auto deadMoved=makePlayer(7,{50,2,60},true);
    mod::others::plan({deadMoved},true,true,true,p);tr.apply({deadMoved},true,true,2750,p,record);
    CHECK(tr.stage(7)==Stage::Collapsing&&p.wants[0].actions==(mod::puppet::DeadPoseBit|mod::puppet::DeadCollapseBit));
    CHECK(std::fabs(p.wants[0].goal->position[0]-10.0)<1e-6&&std::fabs(p.wants[0].goal->position[1]-20.0)<1e-6);
    CHECK(p.wants[0].goal->position[2]>2.01&&p.wants[0].goal->position[2]<2.17);
    CHECK(p.wants[0].goal->rotation[5]>0.1f&&p.wants[0].goal->rotation[8]<0.98f);
    // Past CollapseMs: transitions to Lying (DeadCollapseBit cleared, DeadPoseBit held, flat at death spot).
    mod::others::plan({deadMoved},true,true,true,p);tr.apply({deadMoved},true,true,2000+CollapseMs,p,record);
    CHECK(tr.stage(7)==Stage::Lying&&p.wants[0].actions==mod::puppet::DeadPoseBit);
    CHECK(std::fabs(p.wants[0].goal->position[0]-10.0)<1e-6&&std::fabs(p.wants[0].goal->position[2]-2.18)<1e-6);
    CHECK(std::fabs(p.wants[0].goal->rotation[5]-1.0f)<1e-5&&std::fabs(p.wants[0].goal->rotation[8])<1e-5);
    // Presence says alive again at respawn spot: hides for RespawnHideMs first (disappear), then reappears upright at respawn spot!
    auto respawned=makePlayer(7,{80,5,90},false);
    mod::others::plan({respawned},true,true,true,p);tr.apply({respawned},true,true,4000,p,record);
    CHECK(tr.stage(7)==Stage::Respawning&&!p.wants[0].goal&&tr.respawns()==0);
    mod::others::plan({respawned},true,true,true,p);tr.apply({respawned},true,true,4000+RespawnHideMs-1,p,record);
    CHECK(tr.stage(7)==Stage::Respawning&&!p.wants[0].goal);
    mod::others::plan({respawned},true,true,true,p);tr.apply({respawned},true,true,4000+RespawnHideMs,p,record);
    CHECK(tr.stage(7)==Stage::Alive&&tr.respawns()==1&&p.wants[0].goal);
    CHECK(std::fabs(p.wants[0].goal->position[0]-80.0)<1e-6&&std::fabs(p.wants[0].goal->position[2]-5.0)<1e-6&&std::fabs(p.wants[0].goal->rotation[8]-1.0f)<1e-5);
    // Stage sequence recorded in order.
    CHECK(log.size()==4&&log[0].second==Stage::Collapsing&&log[1].second==Stage::Lying&&log[2].second==Stage::Respawning&&log[3].second==Stage::Alive);
}
void edgeCases(){
    // First seen already dead: starts directly in Lying (no fresh collapse).
    {Tracker tr;Plan p;auto dead=makePlayer(9,{5,1,6},true);
     mod::others::plan({dead},true,true,true,p);tr.apply({dead},true,true,1000,p);
     CHECK(tr.stage(9)==Stage::Lying&&tr.collapses()==0&&p.wants[0].actions==mod::puppet::DeadPoseBit);}
    // Player enters Seam (invisible) while dead, then returns alive after RespawnHideMs: respawns immediately!
    {Tracker tr;Plan p;auto alive=makePlayer(11,{1,0,1},false),dead=makePlayer(11,{1,0,1},true),seam=makePlayer(11,{1,0,1},true,false),back=makePlayer(11,{20,0,20},false);
     mod::others::plan({alive},true,true,true,p);tr.apply({alive},true,true,1000,p);
     mod::others::plan({dead},true,true,true,p);tr.apply({dead},true,true,2000,p);CHECK(tr.stage(11)==Stage::Collapsing);
     mod::others::plan({seam},true,true,true,p);tr.apply({seam},true,true,2500,p);CHECK(tr.stage(11)==Stage::HiddenDead&&!p.wants[0].goal);
     mod::others::plan({back},true,true,true,p);tr.apply({back},true,true,2500+RespawnHideMs,p);
     CHECK(tr.stage(11)==Stage::Alive&&tr.respawns()==1&&p.wants[0].goal&&std::fabs(p.wants[0].goal->position[0]-20.0)<1e-6);}
    // poses == false: still pitches/lies/respawns without setting DeadPoseBit.
    {Tracker tr;Plan p;auto alive=makePlayer(12,{1,0,1},false),dead=makePlayer(12,{1,0,1},true);
     mod::others::plan({alive},true,false,true,p);tr.apply({alive},true,false,1000,p);
     mod::others::plan({dead},true,false,true,p);tr.apply({dead},true,false,2000,p);
     CHECK(tr.stage(12)==Stage::Collapsing&&(p.wants[0].actions&(mod::puppet::DeadPoseBit|mod::puppet::DeadCollapseBit))==0);
     mod::others::plan({dead},true,false,true,p);tr.apply({dead},true,false,4000,p);
     CHECK(tr.stage(12)==Stage::Lying&&(p.wants[0].actions&(mod::puppet::DeadPoseBit|mod::puppet::DeadCollapseBit))==0);}
    // Player leaves roster: pruned (no leak).
    {Tracker tr;Plan p;auto alive=makePlayer(13,{1,0,1},false);
     mod::others::plan({alive},true,true,true,p);tr.apply({alive},true,true,1000,p);CHECK(tr.size()==1);
     mod::others::plan({},true,true,true,p);tr.apply({},true,true,2000,p);CHECK(tr.size()==0);}
}
// A real death (live gn32): the dying player's game event marks his presence PrivateRoom before his Down arrives, so
// here he is never visible and down at once. Connected, fresh and down while invisible is a death in his own event.
Shown privateRoom(uint64_t id,std::array<double,3> pos,bool down,bool connected=true){
    auto v=makePlayer(id,pos,down,false);v.connected=connected;v.render.stale=true;v.render.state.flags|=ds::PrivateRoom;return v;
}
void privateRoomDeath(){
    Tracker tr;Plan p;std::vector<std::pair<uint64_t,Stage>> log;
    auto record=[&](uint64_t id,Stage s){log.push_back({id,s});};
    auto step=[&](const Shown& v,uint64_t now){mod::others::plan({v},true,true,true,p);tr.apply({v},true,true,now,p,record);};
    step(makePlayer(5,{10,8,20},false),1000);                       // seen alive, 6 m up (falling)
    step(privateRoom(5,{10,8,20},false),1100);                      // his death camera: hidden, not down yet
    CHECK(tr.stage(5)==Stage::Alive&&!p.wants[0].goal);
    step(privateRoom(5,{11,2,21},true),1700);                       // Down arrives: landed below where he was seen
    CHECK(tr.stage(5)==Stage::Collapsing&&tr.collapses()==1&&p.wants[0].goal);
    CHECK(p.wants[0].actions==(mod::puppet::DeadPoseBit|mod::puppet::DeadCollapseBit));
    CHECK(std::fabs(p.wants[0].goal->position[0]-11.0)<1e-6&&std::fabs(p.wants[0].goal->position[2]-2.0)<1e-6);
    step(privateRoom(5,{11,2,21},true),1700+CollapseMs);
    CHECK(tr.stage(5)==Stage::Lying&&p.wants[0].actions==mod::puppet::DeadPoseBit&&p.wants[0].goal);
    step(privateRoom(5,{900,-40,700},true),5000);                   // the Seam: his presence is far away, he stays here
    CHECK(tr.stage(5)==Stage::Lying&&p.wants[0].goal&&std::fabs(p.wants[0].goal->position[0]-11.0)<1e-6&&std::fabs(p.wants[0].goal->position[1]-21.0)<1e-6);
    step(privateRoom(5,{40,2,50},false),60000);                     // alive again inside the respawn cutscene
    CHECK(tr.stage(5)==Stage::Respawning&&!p.wants[0].goal);
    step(makePlayer(5,{40,2,50},false),70000);                      // seen again: upright where he respawned
    CHECK(tr.stage(5)==Stage::Alive&&tr.respawns()==1&&p.wants[0].goal&&std::fabs(p.wants[0].goal->position[0]-40.0)<1e-6);
    CHECK(log.size()==4&&log[0].second==Stage::Collapsing&&log[1].second==Stage::Lying&&log[2].second==Stage::Respawning&&log[3].second==Stage::Alive);
    // Down arrives with his presence already in the Seam, far from where he was last seen: the body falls there.
    {Tracker t2;Plan q;auto st=[&](const Shown& v,uint64_t now){mod::others::plan({v},true,true,true,q);t2.apply({v},true,true,now,q);};
     st(makePlayer(6,{10,2,20},false),1000);st(privateRoom(6,{900,-40,700},true),1800);
     CHECK(t2.stage(6)==Stage::Collapsing&&q.wants[0].goal&&std::fabs(q.wants[0].goal->position[0]-10.0)<1e-6&&std::fabs(q.wants[0].goal->position[1]-20.0)<1e-6);}
    // Not shown: never seen alive recently, or not connected (the link, not a death); the link lost while lying hides.
    {Tracker t2;Plan q;auto st=[&](const Shown& v,uint64_t now){mod::others::plan({v},true,true,true,q);t2.apply({v},true,true,now,q);};
     st(makePlayer(8,{10,2,20},false),1000);st(privateRoom(8,{10,2,20},true),1000+SeenRecentMs+1);
     CHECK(t2.stage(8)==Stage::Alive&&!q.wants[0].goal&&t2.collapses()==0);
     st(makePlayer(10,{10,2,20},false),9000);st(privateRoom(10,{10,2,20},true,false),9500);
     CHECK(t2.stage(10)==Stage::Alive&&!q.wants[0].goal);
     st(privateRoom(10,{10,2,20},true),9600);CHECK(t2.stage(10)==Stage::Collapsing);
     st(privateRoom(10,{10,2,20},true,false),9700);CHECK(t2.stage(10)==Stage::HiddenDead&&!q.wants[0].goal);}
    // This game in its own event or loading (show = false): nothing is driven.
    {Tracker t2;Plan q;auto v=makePlayer(14,{10,2,20},false);mod::others::plan({v},true,true,true,q);t2.apply({v},true,true,1000,q);
     auto d=privateRoom(14,{10,2,20},true);mod::others::plan({d},false,true,true,q);t2.apply({d},false,true,1500,q);
     CHECK(t2.stage(14)==Stage::Alive&&!q.wants[0].goal);}
}
// Live 2026-11-22: back alive, the body mirrored the Temporary_Bool0 his own dead state left held on his porter.
void lyingResidue(){
    const unsigned k=lyingControl();CHECK(k<mod::controls::BoolCount);
    auto withTb0=[&](Shown v,bool held){ds::AnimationShown a;if(held){a.animation.held[k/8]|=uint8_t(1u<<(k%8));a.animation.rose[k/8]|=uint8_t(1u<<(k%8));}
        a.fresh=true;v.animation=a;return v;};
    auto tb0=[&](const Plan& p){return p.wants[0].sample&&mod::controls::bit(p.wants[0].sample->held,k);};
    Tracker tr;Plan p;
    auto step=[&](const Shown& v,uint64_t now){mod::others::plan({v},true,true,true,p);tr.apply({v},true,true,now,p);};
    step(withTb0(makePlayer(4,{1,0,1},false),true),1000);              // never died here: mirrored as sent
    CHECK(tr.stage(4)==Stage::Alive&&tb0(p));
    step(withTb0(makePlayer(4,{1,0,1},false),false),1100);
    step(makePlayer(4,{1,0,1},true),2000);step(makePlayer(4,{1,0,1},true),2000+CollapseMs);CHECK(tr.stage(4)==Stage::Lying);
    step(withTb0(makePlayer(4,{5,0,5},false),true),5000);step(withTb0(makePlayer(4,{5,0,5},false),true),5000+RespawnHideMs);
    CHECK(tr.stage(4)==Stage::Alive&&p.wants[0].sample&&!tb0(p)&&!mod::controls::bit(p.wants[0].sample->rose,k));   // left over: masked
    step(withTb0(makePlayer(4,{5,0,5},false),true),9000);CHECK(p.wants[0].sample&&!tb0(p));                     // still held: still masked
    step(withTb0(makePlayer(4,{5,0,5},false),false),9100);CHECK(p.wants[0].sample&&!tb0(p));
    step(withTb0(makePlayer(4,{5,0,5},false),true),9200);CHECK(tb0(p));                                          // released once: as sent
}
}
int main(){
    geometry();lifecycle();edgeCases();privateRoomDeath();lyingResidue();
    if(failures){std::fprintf(stderr,"death_pose: %u checks failed\n",failures);return 1;}
    std::puts("death_pose: pitch geometry, collapse -> lying -> hide -> respawn, first-seen lying, Seam return, poses off, prune, death in his own event, lying control left over passed");
    return 0;
}
