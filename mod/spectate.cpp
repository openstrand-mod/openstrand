#include "spectate.h"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstring>
#include <mutex>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::spectate {
namespace {
bool q(const discovery::Sampler& s,uint64_t address,uint64_t& value){
    return address&&address<0x800000000000ULL&&s.read(address,&value,8);
}
bool finitePose(const Pose& p){
    if(!p.available||!p.coherent)return false;
    for(double x:p.position)if(!std::isfinite(x)||std::abs(x)>MaxCoord)return false;
    for(float x:p.rotation)if(!std::isfinite(x))return false;
    return true;
}
double dist3(const std::array<double,3>& a,const std::array<double,3>& b){
    return std::sqrt((a[0]-b[0])*(a[0]-b[0])+(a[1]-b[1])*(a[1]-b[1])+(a[2]-b[2])*(a[2]-b[2]));
}
bool finiteTransform(const puppet::Transform& t){
    for(double x:t.position)if(!std::isfinite(x)||std::abs(x)>MaxCoord)return false;
    for(float x:t.rotation)if(!std::isfinite(x))return false;
    return true;
}
std::u16string asciiWide(const std::string& s){
    std::u16string out;out.reserve(s.size());
    for(unsigned char c:s)if(c>=0x20&&c<0x7f)out.push_back(char16_t(c));
    return out;
}
std::string cleanName(const std::string& raw,uint64_t id){
    std::string out;
    for(unsigned char c:raw)if(c>=0x20&&c<0x7f&&out.size()<32)out.push_back(char(c));
    return out.empty()?"Player "+std::to_string(id):out;
}
}

uint64_t findCamera(const discovery::Sampler& s,uint64_t porter,uint64_t cameraVtable){
    if(!porter||!cameraVtable)return 0;
    uint64_t child=0;
    if(!q(s,porter+puppet::FirstChildOffset,child))return 0;
    uint64_t found=0;unsigned count=0;
    for(unsigned n=0;child;++n){
        if(n>=MaxChildren)return 0;
        uint64_t back=0;
        if(!q(s,child+puppet::ParentOffset,back))return 0;
#ifndef MUTANT_SPECTATE_CAMERA_PARENT
        if(back!=porter)return 0;
#endif
        uint64_t vt=0;
        if(q(s,child,vt)&&vt==cameraVtable){
            ++count;
            if(!found)found=child;
        }
        if(!q(s,child+puppet::NextSiblingOffset,child))return 0;
    }
#ifdef MUTANT_SPECTATE_CAMERA_UNIQUE
    count=std::min(count,1u);
#endif
    return count==1?found:0;
}

bool verifyCamera(const discovery::Sampler& s,uint64_t porter,uint64_t camera,uint64_t cameraVtable){
#ifdef MUTANT_SPECTATE_CAMERA_IDENTITY
    (void)s;(void)porter;(void)cameraVtable;
    return camera!=0;
#else
    if(!porter||!camera||!cameraVtable)return false;
    uint64_t vt=0,back=0;
    return q(s,camera,vt)&&vt==cameraVtable&&q(s,camera+puppet::ParentOffset,back)&&back==porter;
#endif
}

std::optional<puppet::Transform> followCamera(const std::array<double,3>& targetPos,double targetYaw,
                                              double orbitYaw,double orbitPitch,double distance,double lookHeight){
#ifndef MUTANT_SPECTATE_FINITE
    for(double v:targetPos)if(!std::isfinite(v)||std::abs(v)>MaxCoord)return std::nullopt;
    if(!std::isfinite(targetYaw)||!std::isfinite(orbitYaw)||!std::isfinite(orbitPitch)||!std::isfinite(distance)||!std::isfinite(lookHeight))return std::nullopt;
#endif
    const double d=std::clamp(distance,MinDistance,MaxDistance);
#ifndef MUTANT_SPECTATE_PITCH
    const double pitch=std::clamp(orbitPitch,MinPitch,MaxPitch);
#else
    const double pitch=orbitPitch;
#endif
    const double yaw=targetYaw+orbitYaw;
    const double sy=std::sin(yaw),cy=std::cos(yaw);
    const double sp=std::sin(pitch),cp=std::cos(pitch);
    puppet::Transform out;
#ifndef MUTANT_SPECTATE_OFFSET
    const double fx=targetPos[0],fy=targetPos[1],fz=targetPos[2]+lookHeight;
    out.position={fx-d*cp*sy,fy-d*cp*cy,fz+d*sp};
#else
    out.position=targetPos;
#endif
    // Right-handed Z-up basis: rows are Right, Forward (toward focus), Up.
    out.rotation={
        float(cy),     float(-sy),    0.0f,
        float(cp*sy),  float(cp*cy),  float(-sp),
        float(sp*sy),  float(sp*cy),  float(cp)
    };
    return out;
}

namespace {
bool localHuman(const discovery::Sampler& s,uint64_t p){
    uint32_t number=1;uint8_t human[2]{};
    return p&&s.read(p+0x88,&number,4)&&number==0&&s.read(p+0x78,human,2)&&human[0]!=0&&human[1]==0;
}
template<class F> uint64_t eachPlayer(const discovery::Sampler& s,uint64_t managerSlot,F f){
    uint64_t manager=0,list=0;int32_t count=0;
    if(!q(s,managerSlot,manager)||!manager||!s.read(manager+0x38,&count,4)||count<=0||count>16||!q(s,manager+0x40,list)||!list)return 0;
    for(int32_t i=0;i<count;++i){uint64_t p=0;if(q(s,list+8ull*uint32_t(i),p)&&localHuman(s,p)&&f(p))return p;}
    return 0;
}
bool contains(const std::vector<uint64_t>& v,uint64_t x){return x&&std::find(v.begin(),v.end(),x)!=v.end();}
}

uint64_t findPlayer(const discovery::Sampler& s,uint64_t managerSlot,uint64_t porter){
    if(!porter)return 0;
    return eachPlayer(s,managerSlot,[&](uint64_t p){uint64_t owner=0;return q(s,p+0x70,owner)&&owner==porter;});
}
bool playerLive(const discovery::Sampler& s,uint64_t managerSlot,uint64_t player){
    return player&&eachPlayer(s,managerSlot,[&](uint64_t p){return p==player;})==player;
}
std::optional<std::vector<uint64_t>> readStack(const discovery::Sampler& s,uint64_t player){
    int32_t count=0;uint64_t entries=0;
    if(!player||!s.read(player+StackCount,&count,4)||count<0||count>int32_t(MaxStack))return std::nullopt;
    std::vector<uint64_t> out;
    if(!count)return out;
    if(!q(s,player+StackEntries,entries)||!entries)return std::nullopt;
    for(int32_t i=0;i<count;++i){
        uint64_t weak=0;
        if(!s.read(entries+StackEntrySize*uint32_t(i),&weak,8))return std::nullopt;
        out.push_back(weak>=WeakBase?weak-WeakBase:0);
    }
    return out;
}
std::optional<bool> hasComponent(const discovery::Sampler& s,uint64_t entity,uint64_t typeRecord){
    uint16_t rec[2]{};int32_t count=0;uint64_t ids=0;
    if(!entity||!s.read(typeRecord,rec,4)||rec[0]==0xffff)return std::nullopt;
    if(!s.read(entity+ComponentIdCount,&count,4)||count<0||count>4096)return std::nullopt;
    if(!count)return false;
    if(!q(s,entity+ComponentIds,ids)||!ids)return std::nullopt;
    std::vector<uint16_t> table(static_cast<size_t>(count));
    if(!s.read(ids,table.data(),table.size()*2))return std::nullopt;
    for(uint16_t id:table){
#ifndef MUTANT_SPECTATE_COMPONENT_RANGE
        if(uint16_t(id-rec[0])<=rec[1])return true;
#else
        if(id==rec[0])return true;
#endif
    }
    return false;
}
std::optional<bool> hasAnyComponent(const discovery::Sampler& s,uint64_t entity,const std::vector<uint64_t>& typeRecords){
    bool unknown=false;
    for(size_t i=0;i<typeRecords.size();++i){
#ifdef MUTANT_SPECTATE_THIRD_DS
        if(i)break;   // the base record only
#endif
        auto r=hasComponent(s,entity,typeRecords[i]);
        if(!r)unknown=true;else if(*r)return true;
    }
    if(unknown||typeRecords.empty())return std::nullopt;
    return false;
}
std::vector<uint64_t> plainCameras(const discovery::Sampler& s,const std::vector<uint64_t>& stack,uint64_t cameraVtable,const std::vector<uint64_t>& thirdPersonTypes){
    std::vector<uint64_t> out;
    if(stack.empty())return out;
    for(auto it=stack.rbegin();it!=stack.rend();++it){
        uint64_t vt=0,parent=1;
        if(!*it||!q(s,*it,vt)||vt!=cameraVtable||contains(out,*it))continue;
        // Never the camera shown (the top: in play the porter's), and never a camera that is a child of an entity: the
        // porter's camera (a child of DSPlayerEntity) has components that need that parent, and a copy without one
        // crashed the game in its first update (live 2026-11-22, 0x269d9a0 -> 0x235c990 on a null parent).
#ifndef MUTANT_SPECTATE_TEMPLATE_TOP
        if(*it==stack.back())continue;
#endif
#ifndef MUTANT_SPECTATE_TEMPLATE_PARENT
        if(!s.read(*it+puppet::ParentOffset,&parent,8)||parent!=0)continue;
#endif
        auto third=hasAnyComponent(s,*it,thirdPersonTypes);
        if(third&&!*third)out.push_back(*it);
    }
    return out;
}

bool plainResource(const discovery::Sampler& s,uint64_t resource,uint64_t resourceVtable,const std::vector<uint64_t>& forbidden,int32_t maxComponents){
    uint64_t vt=0,list=0;int32_t count=0;
#ifdef MUTANT_SPECTATE_FLYOVER_EMPTY
    maxComponents=64;
#endif
    if(!resource||!q(s,resource,vt)||vt!=resourceVtable)return false;
    if(!s.read(resource+ResourceComponentCount,&count,4)||count<0||count>std::min(maxComponents,64))return false;
    if(!count)return true;
    if(!q(s,resource+ResourceComponents,list)||!list)return false;
    for(int32_t i=0;i<count;++i){
        uint64_t r=0,rv=0;
        if(!q(s,list+8ull*uint32_t(i),r)||!r||!q(s,r,rv))return false;
#ifndef MUTANT_SPECTATE_RESOURCE_THIRD
        if(std::find(forbidden.begin(),forbidden.end(),rv)!=forbidden.end())return false;
#endif
    }
    return true;
}

bool PushedCamera::push(uint64_t porter,const puppet::Transform& at,std::string& why){
    if(camera_){why="a camera is already pushed";return false;}
    if(!api_.available()){why="camera stack unavailable";return false;}
    const uint64_t player=api_.player(porter);
    if(!player){why="no local player";return false;}
    auto before=api_.stack(player);
    if(!before||before->empty()){why="camera stack unreadable";return false;}
    const uint64_t cam=api_.make(player,at);
    if(!cam){why="no plain camera to copy";return false;}
    if(contains(*before,cam)||!api_.ours(cam)){why="made camera not the mod's";api_.remove(cam);return false;}
    api_.push(player,cam);
    auto after=api_.stack(player);
#ifndef MUTANT_SPECTATE_PUSH_TOP
    const bool onTop=after&&!after->empty()&&after->back()==cam;
#else
    const bool onTop=true;
#endif
    if(onTop){
        player_=player;camera_=cam;++pushes_;depth_=unsigned(after?after->size():0);top_=cam;
        if(log_){std::ostringstream o;o<<"SPECTATE pushed camera 0x"<<std::hex<<cam<<" on player 0x"<<player<<std::dec<<" (stack "<<depth_<<")\n";log_(o.str());}
        return true;
    }
    // Not on top: take it back off if the stack holds it (it is the mod's), then out of the world.
    player_=player;camera_=cam;
    pop("push did not put the camera on top");
    why="push did not put the camera on top";
    return false;
}
PushedCamera::Where PushedCamera::where(){
    if(!camera_)return Where::None;
    if(!api_.live(player_)){depth_=0;top_=0;return Where::Gone;}
    auto st=api_.stack(player_);
    if(!st){depth_=0;top_=0;return Where::Gone;}
    depth_=unsigned(st->size());top_=st->empty()?0:st->back();
    if(!contains(*st,camera_)||!api_.ours(camera_))return Where::Gone;
#ifndef MUTANT_SPECTATE_COVERED
    return top_==camera_?Where::Top:Where::Covered;
#else
    return Where::Top;
#endif
}
bool PushedCamera::write(const puppet::Transform& t){
    return camera_&&api_.ours(camera_)&&api_.write(camera_,t);
}
Pose PushedCamera::read() const {return camera_&&api_.read?api_.read(camera_):Pose{};}
bool PushedCamera::pop(const char* reason){
    if(!camera_)return false;
    const uint64_t player=player_,cam=camera_;
    const bool live=api_.live(player);
    const bool mine=api_.ours(cam);
    auto st=live?api_.stack(player):std::nullopt;
    bool popped=false;
#ifndef MUTANT_SPECTATE_POP_GONE
    const bool may=live&&mine&&st&&contains(*st,cam);
#else
    const bool may=live&&st&&!st->empty();
#endif
    if(may){
#ifndef MUTANT_SPECTATE_POP_FOREIGN
        api_.pop(player,cam);
#else
        api_.pop(player,st->back());
#endif
        ++pops_;popped=true;
    }else ++popSkipped_;
    if(mine)api_.remove(cam);
#ifndef MUTANT_SPECTATE_POP_TWICE
    camera_=0;player_=0;
#endif
    top_=0;depth_=0;
    if(log_){std::ostringstream o;o<<"SPECTATE "<<(popped?"popped":"did not pop")<<" camera 0x"<<std::hex<<cam<<std::dec<<" ("<<(reason?reason:"stopped")
        <<(popped?"":!live?": player gone":!mine?": no longer the mod's entity":": not on the stack")<<")\n";log_(o.str());}
    return popped;
}

Command parseCommand(const std::string& text,const std::string& stamp){
    Command none;
    if(stamp.empty())return none;
    std::istringstream in(text);
    std::vector<std::string> w;
    for(std::string tok;in>>tok;)w.push_back(tok);
    if(w.size()<2)return none;
#ifndef MUTANT_SPECTATE_STAMP
    if(w.back()!=stamp)return none;
#endif
    w.pop_back();
    if(w.size()==1&&(w[0]=="stop"||w[0]=="esc"))return {Command::Kind::Stop,0,0,0};
    if(w.size()==2&&w[0]=="spectate"){
        if(w[1]=="stop"||w[1]=="0")return {Command::Kind::Stop,0,0,0};
        const std::string& arg=w[1];
#ifndef MUTANT_SPECTATE_PARSE
        if(arg.empty()||arg.size()>15||arg[0]=='0'||arg.find_first_not_of("0123456789")!=std::string::npos)return none;
#endif
        uint64_t id=0;
        try{id=std::stoull(arg);}catch(const std::exception&){return none;}
#ifndef MUTANT_SPECTATE_PARSE
        if(id==0||id>MaxRelayId)return none;
#endif
        return {Command::Kind::Watch,id,0,0};
    }
    if(w.size()==3&&w[0]=="orbit"){
        try{
            size_t p1=0,p2=0;
            long dx=std::stol(w[1],&p1),dy=std::stol(w[2],&p2);
            if(p1!=w[1].size()||p2!=w[2].size()||dx<-2000||dx>2000||dy<-2000||dy>2000)return none;
            return {Command::Kind::Orbit,0,int32_t(dx),int32_t(dy)};
        }catch(const std::exception&){return none;}
    }
    return none;
}

Controller::Controller(CameraApi camera,InputGate input,HudCaption hud,uint64_t selfId,std::function<void(const std::string&)> log,StackApi stack)
    :cameraApi_(std::move(camera)),pushed_(std::move(stack),log),input_(std::move(input)),hud_(std::move(hud)),selfId_(selfId),log_(std::move(log)){}

Controller::~Controller(){
    stop("shutdown");
}

bool Controller::watch(uint64_t relayId,std::string name){
    if(!relayId){++refusals_;if(log_)log_("SPECTATE refused: zero relay id\n");return false;}
#ifndef MUTANT_SPECTATE_SELF
    if(selfId_&&relayId==selfId_){
        ++refusals_;
        if(log_)log_("SPECTATE refused: cannot watch self\n");
        notices_.push_back(u"Spectate: cannot watch yourself.");
        return false;
    }
#endif
    pendingId_=relayId;
    pendingName_=std::move(name);
    return true;
}

void Controller::orbit(int32_t dx,int32_t dy){
    if(!active_)return;
    const int32_t cx=std::clamp(dx,-2000,2000),cy=std::clamp(dy,-2000,2000);
    orbitYaw_+=double(cx)*MouseSensitivity;
    // Wrap orbitYaw_ into [-pi, pi] to keep precision clean over long sessions.
    constexpr double Pi=3.14159265358979323846;
    while(orbitYaw_>Pi)orbitYaw_-=2*Pi;
    while(orbitYaw_<-Pi)orbitYaw_+=2*Pi;
    orbitPitch_=std::clamp(orbitPitch_+double(cy)*MouseSensitivity,MinPitch,MaxPitch);
}

void Controller::stop(const char* reason){
    pendingId_.reset();
    pendingName_.clear();
    if(!active_)return;
    const bool canRestore=camera_&&porter_&&cameraApi_.alive&&cameraApi_.alive(porter_,camera_);
    release(reason?reason:"stopped",canRestore,u"Returned camera to Sam.");
}

void Controller::beforeRemove(const std::vector<uint64_t>& liveKeys){
    if(!active_)return;
#ifndef MUTANT_SPECTATE_BODY_GONE
    if(std::find(liveKeys.begin(),liveKeys.end(),targetId_)==liveKeys.end()){
        const bool canRestore=camera_&&porter_&&cameraApi_.alive&&cameraApi_.alive(porter_,camera_);
        release("target body about to be removed",canRestore,u"Spectate ended: player left.");
    }
#else
    (void)liveKeys;
#endif
}

void ScriptedHold::filter(bool spectating,pad::Gamepad& pad,pad::Keys& keys){
    auto held=[&](uint8_t vk){for(size_t i=0;i<keys.count;++i)if(keys.vk[i]==vk)return true;return false;};
    if(spectating){
        // Everything the script holds is the mod's while a watch runs; remember the keys and buttons still down.
        latchedCount_=0;
        for(size_t i=0;i<keys.count&&i<latched_.size();++i)latched_[latchedCount_++]=keys.vk[i];
        latchedMouse_=keys.mouseButtons;
        pad=pad::Gamepad{};keys=pad::Keys{};
        return;
    }
#ifndef MUTANT_SPECTATE_SCRIPT_LATCH
    // After the watch: a key or mouse button that was down when it ended stays away from the game until released.
    uint8_t keep=0;
    for(uint8_t i=0;i<latchedCount_;++i)if(held(latched_[i]))latched_[keep++]=latched_[i];
    latchedCount_=keep;
    latchedMouse_&=keys.mouseButtons;
    if(latchedCount_||latchedMouse_){
        pad::Keys out=keys;out.count=0;
        for(size_t i=0;i<keys.count;++i){
            bool latched=false;for(uint8_t j=0;j<latchedCount_;++j)latched|=latched_[j]==keys.vk[i];
            if(!latched)out.vk[out.count++]=keys.vk[i];
        }
        out.mouseButtons=uint8_t(keys.mouseButtons&~latchedMouse_);
        keys=out;
    }
#endif
}

std::vector<std::u16string> Controller::takeNotices(){
    auto out=std::move(notices_);
    notices_.clear();
    return out;
}

void Controller::showCaption(){
    if(!hud_.show)return;
    if(hudShown_&&hud_.hide)hud_.hide();
    hudShown_=hud_.show(u"Spectating (Esc to return)",u"Watching "+asciiWide(targetName_));
}

bool Controller::cameraAlive(){
    if(stackRoute_)return pushed_.held()&&pushed_.where()==PushedCamera::Where::Top;
    return camera_&&porter_&&cameraApi_.alive&&cameraApi_.alive(porter_,camera_);
}
bool Controller::writeCamera(const puppet::Transform& t){
    if(stackRoute_)return pushed_.write(t);
    return cameraApi_.write&&cameraApi_.write(porter_,camera_,t);
}

bool Controller::applyPose(const std::array<double,3>& pos,double yaw){
    if(!active_||!camera_||!porter_)return false;
    if(!cameraAlive())return false;
    auto cam=followCamera(pos,yaw,orbitYaw_,orbitPitch_,distance_);
    if(!cam)return false;
    if(!writeCamera(*cam))return false;
    lastWritten_=*cam;
    ++writes_;
    return true;
}

bool Controller::enterTarget(const LocalContext& local,const Target& t,bool switching){
#ifndef MUTANT_SPECTATE_TARGET_VISIBLE
    if(!t.visible){
        ++refusals_;
        if(log_)log_("SPECTATE refused: target not visible\n");
        notices_.push_back(u"Cannot watch: player is not visible.");
        return false;
    }
#endif
#ifndef MUTANT_SPECTATE_NO_BODY
    if(!t.body||!t.bodyAlive){
        ++refusals_;
        if(log_)log_("SPECTATE refused: target has no live body\n");
        notices_.push_back(u"Cannot watch: player is not nearby.");
        return false;
    }
#endif
    if(!finiteTransform(t.pose)||!std::isfinite(t.yaw)){
        ++refusals_;
        if(log_)log_("SPECTATE refused: target pose not finite\n");
        return false;
    }
    if(!switching){
        stackRoute_=false;pushRefusal_.clear();
        // The free fallback: the porter's own CameraEntity, its resting pose saved for the restore.
        uint64_t cam=0;Pose current;
        auto findFree=[&]()->bool{
            if(!cameraApi_.find||!cameraApi_.read||!cameraApi_.alive||!cameraApi_.write){
                ++refusals_;
                if(log_)log_("SPECTATE refused: camera API unavailable\n");
                return false;
            }
            cam=cameraApi_.find(local.porter);
            if(!cam){
                ++refusals_;
                if(log_)log_("SPECTATE refused: CameraEntity not found\n");
                notices_.push_back(u"Spectate unavailable: camera not found.");
                return false;
            }
            current=cameraApi_.read(cam);
            if(!finitePose(current)){
                ++refusals_;
                if(log_)log_("SPECTATE refused: camera pose unreadable\n");
                return false;
            }
            return true;
        };
        const bool tryStack=pushed_.available();
        if(!tryStack&&!findFree())return false;
#ifndef MUTANT_SPECTATE_INPUT
        if(input_.take&&!input_.take()){
            ++refusals_;
            if(log_)log_("SPECTATE refused: could not hold local input\n");
            return false;
        }
        inputHeld_=true;
#endif
        porter_=local.porter;
        if(tryStack){
            // The camera-stack route: a camera of the game's own kind, pushed on top, made at the follow pose.
            auto at=followCamera(t.pose.position,t.yaw,0,DefaultPitch,FollowDistance);
            std::string why="follow pose not finite";
            if(at&&pushed_.push(local.porter,*at,why)){stackRoute_=true;camera_=pushed_.camera();}
            else{
                // No camera of the game's own kind can be pushed (live 2026-11-22: only the porter's camera exists in
                // play). The porter's camera cannot be written either (its third-person component wins every frame), so
                // the watch ends here: input back, and cameraOverridden() set so the roster's watch shows the map marker.
                pushRefusal_=why;
                if(inputHeld_){if(input_.give)input_.give();inputHeld_=false;}
                porter_=0;
                ++refusals_;
#ifndef MUTANT_SPECTATE_REFUSAL_MARKER
                cameraOverridden_=true;
#endif
                lastReason_="no camera to push: "+why;
                if(log_)log_("SPECTATE refused: camera push refused ("+why+"); the game keeps its own camera\n");
                notices_.push_back(u"Spectate unavailable: the game keeps its own camera.");
                return false;
            }
        }
        if(!stackRoute_){camera_=cam;savedCamera_=puppet::transform(current);}
    }else{
#ifdef MUTANT_SPECTATE_SWITCH_SAVE
        if(cameraApi_.read){
            auto current=cameraApi_.read(camera_);
            if(finitePose(current))savedCamera_=puppet::transform(current);
        }
#endif
    }
    active_=true;
    overrides_=0;
    if(!switching)cameraOverridden_=false;
    targetId_=t.id;
    targetBody_=t.body;
    targetName_=cleanName(t.name.empty()?pendingName_:t.name,t.id);
    lastTargetPos_=t.pose.position;
    lastTargetYaw_=t.yaw;
    orbitYaw_=0;
    orbitPitch_=DefaultPitch;
    distance_=FollowDistance;
    if(!applyPose(lastTargetPos_,lastTargetYaw_)){
        release("initial camera write failed",true,u"Spectate failed: camera write refused.");
        ++refusals_;
        return false;
    }
    ++starts_;
    showCaption();
    if(log_){
        std::ostringstream o;
        o<<"SPECTATE watching "<<targetId_<<" ("<<targetName_<<") body=0x"<<std::hex<<targetBody_<<" camera=0x"<<camera_<<std::dec<<"\n";
        log_(o.str());
    }
    notices_.push_back(u"Watching "+asciiWide(targetName_)+u". Press Esc to return.");
    return true;
}

void Controller::release(const char* reason,bool restoreCamera,const std::u16string& notice){
    lastReason_=reason?reason:"stopped";
    // The camera-stack route: pop exactly the camera the mod pushed (PushedCamera re-reads the stack first).
#ifndef MUTANT_SPECTATE_POP_RELEASE
    if(pushed_.held())pushed_.pop(lastReason_.c_str());
#endif
    if(!stackRoute_&&restoreCamera&&camera_&&porter_&&cameraApi_.write){
#ifndef MUTANT_SPECTATE_RESTORE
        if(!cameraApi_.alive||cameraApi_.alive(porter_,camera_))cameraApi_.write(porter_,camera_,savedCamera_);
#endif
    }
    if(inputHeld_){
#ifndef MUTANT_SPECTATE_INPUT
        if(input_.give)input_.give();
#endif
        inputHeld_=false;
    }
    if(hudShown_){
        if(hud_.hide)hud_.hide();
        hudShown_=false;
    }
    active_=false;
    stackRoute_=false;
    porter_=0;
    camera_=0;
    targetId_=0;
    targetBody_=0;
    targetName_.clear();
    lastWritten_.reset();
    ++stops_;
    if(log_)log_("SPECTATE stopped: "+lastReason_+"\n");
    if(!notice.empty())notices_.push_back(notice);
}

void Controller::tick(const LocalContext& local,const std::vector<Target>& targets){
    // Drain any queued input events while input is held.
    InputSample sample{};
    if(inputHeld_&&input_.poll)sample=input_.poll();

    if(active_){
        // 1. World reload or local porter lost: NEVER touch old camera address.
#ifndef MUTANT_SPECTATE_WORLD
        if(!local.porter||local.porter!=porter_){
            release("world changed",false,u"Spectate ended: world changed.");
            pendingId_.reset();
            return;
        }
#endif
        // 2. Camera identity check. On the stack route: the pushed camera is still the mod's and on the stack; a camera
        //    of the game on top of it (an event or cutscene of this game) ends the watch.
        if(stackRoute_){
            const auto w=pushed_.where();
            if(w==PushedCamera::Where::Covered){
                release("game camera took the view",true,u"Spectate ended.");
                pendingId_.reset();
                return;
            }
            if(w!=PushedCamera::Where::Top){
                release("camera lost",false,u"Spectate ended: camera unavailable.");
                pendingId_.reset();
                return;
            }
        }else{
            const bool camOk=cameraApi_.alive&&cameraApi_.alive(porter_,camera_);
            if(!camOk){
                release("camera lost",false,u"Spectate ended: camera unavailable.");
                pendingId_.reset();
                return;
            }
        }
        // 3. Esc key returns camera immediately.
#ifndef MUTANT_SPECTATE_ESC
        if(sample.escape||local.escPressed){
            release("esc",true,u"Returned camera to Sam.");
            pendingId_.reset();
            return;
        }
#endif
        // 4. Local gameplay gate (game event, cutscene, menu, death, caught, chat).
#ifndef MUTANT_SPECTATE_LOCAL_GATE
        if(!local.allowed||!local.porterValid){
            release("local gameplay gated",true,u"Spectate ended.");
            pendingId_.reset();
            return;
        }
#endif
        // 5. Handle a pending switch to another player (preserving original savedCamera_).
        if(pendingId_){
            const uint64_t nextId=*pendingId_;
            pendingId_.reset();
            if(nextId!=targetId_){
                const Target* found=nullptr;
                for(const auto& t:targets)if(t.id==nextId){found=&t;break;}
                if(found)enterTarget(local,*found,true);
                else{++refusals_;if(log_)log_("SPECTATE switch refused: target not found\n");notices_.push_back(u"Cannot watch: player is not nearby.");}
            }
            pendingName_.clear();
            if(!active_)return;
        }
        // 6. Verify watched target still exists, is visible, and has the same live body.
        const Target* cur=nullptr;
        for(const auto& t:targets)if(t.id==targetId_){cur=&t;break;}
#ifndef MUTANT_SPECTATE_BODY_GONE
        if(!cur||!cur->body||!cur->bodyAlive){
            release("target body removed",true,u"Spectate ended: player left.");
            return;
        }
#endif
#ifndef MUTANT_SPECTATE_TARGET_VISIBLE
        if(!cur||!cur->visible){
            release("target no longer visible",true,u"Spectate ended: player unavailable.");
            return;
        }
#endif
#ifndef MUTANT_SPECTATE_BODY_CHANGED
        // The same player's body made again (the others code remakes a body on a new world or after the game took it
        // back): it is live and visible (checked above), so the watch follows the new body instead of ending.
        if(cur&&cur->body!=targetBody_){
            if(log_){std::ostringstream o;o<<"SPECTATE body of "<<targetId_<<" remade: 0x"<<std::hex<<targetBody_<<" -> 0x"<<cur->body<<std::dec<<", following it\n";log_(o.str());}
            targetBody_=cur->body;++retargets_;
        }
#endif
        // 7. The game's camera component moved the camera since the mod's last write: the free camera does not hold.
#ifndef MUTANT_SPECTATE_OVERRIDE
        if(lastWritten_&&(stackRoute_||cameraApi_.read)){
            const auto now=stackRoute_?pushed_.read():cameraApi_.read(camera_);
            if(finitePose(now)&&dist3(now.position,lastWritten_->position)>OverrideTolerance)++overrides_;
            else overrides_=0;
            if(overrides_>=OverrideTicks){
                cameraOverridden_=true;
                release("camera driven by the game",true,u"Spectate unavailable: the game keeps its own camera.");
                return;
            }
        }
#endif
        if(cur){
            if(sample.mouseDx||sample.mouseDy)orbit(sample.mouseDx,sample.mouseDy);
            if(finiteTransform(cur->pose)&&std::isfinite(cur->yaw)){
                lastTargetPos_=cur->pose.position;
                lastTargetYaw_=cur->yaw;
            }
            if(!applyPose(lastTargetPos_,lastTargetYaw_)){
                release("camera write failed",true,u"Spectate ended: camera write failed.");
                return;
            }
        }
        return;
    }

    // Idle: process a pending watch request if one was queued.
    if(!pendingId_)return;
    const uint64_t want=*pendingId_;
    pendingId_.reset();
#ifndef MUTANT_SPECTATE_LOCAL_GATE
    if(!local.allowed||!local.porter||!local.porterValid){
        ++refusals_;
        if(log_)log_("SPECTATE refused: local gameplay not allowed\n");
        notices_.push_back(u"Cannot watch right now.");
        pendingName_.clear();
        return;
    }
#endif
    const Target* found=nullptr;
    for(const auto& t:targets)if(t.id==want){found=&t;break;}
    if(!found){
        ++refusals_;
        if(log_)log_("SPECTATE refused: player "+std::to_string(want)+" not in nearby roster\n");
        notices_.push_back(u"Cannot watch: player is not nearby.");
        pendingName_.clear();
        return;
    }
    enterTarget(local,*found,false);
    pendingName_.clear();
}

bool Controller::frame(){
    if(!active_||!camera_||!porter_)return false;
#ifndef MUTANT_SPECTATE_FRAME
    if(!cameraAlive())return false;
#endif
    // If the body pose can be read directly on this frame, follow its exact current position; otherwise keep last.
    std::array<double,3> pos=lastTargetPos_;
    if(targetBody_&&cameraApi_.bodyPose){
        auto p=cameraApi_.bodyPose(targetBody_);
        if(finitePose(p))pos=p.position;
    }
    auto cam=followCamera(pos,lastTargetYaw_,orbitYaw_,orbitPitch_,distance_);
    if(!cam)return false;
    if(!writeCamera(*cam))return false;
    lastWritten_=*cam;
    ++writes_;
    return true;
}

CameraApi nativeApi(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;
    throw std::runtime_error("native spectate API requires Windows");
#else
    // Entity_ExportedSetWorldTransform (0x2361ea0), same signature pinned in puppet.cpp.
    static const std::vector<uint8_t> sig={0x48,0x85,0xc9,0x74,0x1c,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0xce,0xe0,0xf7,0xff,0x33,0xd2,0x48,0x8b,0xcb,0xe8,0xa4,0xa0,0xff,0xff};
    static std::atomic<uint64_t> checkedFor{0};
    if(checkedFor.load(std::memory_order_acquire)!=s.base){
        unsigned count=0;
        for(auto section:s.sections)if(section.executable){
            if(section.size>128*1024*1024)throw std::runtime_error("spectate code size cap");
            std::vector<uint8_t> code(section.size);
            if(!s.readOnce(section.address,code.data(),code.size()))throw std::runtime_error("spectate code unreadable");
            auto at=code.begin();
            while((at=std::search(at,code.end(),sig.begin(),sig.end()))!=code.end()){
                ++count;
                if(section.address+size_t(at-code.begin())!=s.base+SetWorldTransformRva)
                    throw std::runtime_error("spectate SetWorldTransform signature moved/duplicated");
                ++at;
            }
        }
        if(count!=1)throw std::runtime_error("spectate SetWorldTransform signature missing/ambiguous");
        checkedFor.store(s.base,std::memory_order_release);
    }
    auto place=reinterpret_cast<puppet::PlaceFn>(s.base+SetWorldTransformRva);
    auto* sp=&s;
    const uint64_t vt=s.base+CameraVtable;
    CameraApi api;
    api.find=[sp,vt](uint64_t porter){return findCamera(*sp,porter,vt);};
    api.alive=[sp,vt](uint64_t porter,uint64_t camera){return verifyCamera(*sp,porter,camera,vt);};
    api.read=[sp](uint64_t camera){return puppet::readEntityPose(*sp,camera);};
    api.write=[sp,vt,place](uint64_t porter,uint64_t camera,const puppet::Transform& t){
        if(!finiteTransform(t)||!verifyCamera(*sp,porter,camera,vt))return false;
        place(camera,&t);
        return true;
    };
    api.bodyPose=[sp](uint64_t body){return puppet::readEntityPose(*sp,body);};
    return api;
#endif
}

StackApi nativeStackApi(discovery::Sampler& s,std::function<bool()> gameThread){
#ifndef _WIN32
    (void)s;(void)gameThread;
    throw std::runtime_error("native camera stack API requires Windows");
#else
    struct Entry{uint64_t rva;std::vector<uint8_t> bytes;};
    // ActivateCamera and DeactivateCamera (prologue through the stack lock lea), and the stack top getter 0x23c5ea0's
    // read of count +0xe8 / entries +0xf0 / entry - 0x20 (checked, never called). Each is unique in ds.exe 13300582.
    static const std::array<Entry,3> entries={{
        {ActivateCameraRva,{0x4c,0x8b,0xdc,0x53,0x48,0x81,0xec,0xb0,0x00,0x00,0x00,0x48,0x8b,0x05,0xae,0xdf,0xb9,0x02,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x60,0x49,0x89,0x73,0xf0,0x48,0x8d,0x99,0xf8,0x00,0x00,0x00,0x49,0x89,0x7b}},
        {DeactivateCameraRva,{0x4c,0x8b,0xdc,0x53,0x48,0x81,0xec,0xb0,0x00,0x00,0x00,0x48,0x8b,0x05,0xee,0xc4,0xb9,0x02,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x60,0x49,0x89,0x6b,0x20,0x48,0x8d,0x99,0xf8,0x00,0x00,0x00,0x49,0x89,0x73}},
        {0x23c5eca,{0x48,0x63,0x87,0xe8,0x00,0x00,0x00,0x85,0xc0,0x7e,0x1f,0x48,0x8d,0x0c,0x40,0x48,0x8b,0x87,0xf0,0x00,0x00,0x00,0x48,0x8b,0x54,0xc8,0xe8,0x33,0xc0,0x48,0x85,0xd2,0x48,0x8d,0x7a,0xe0,0x48,0x0f,0x44,0xf8,0xeb,0x04,0x33,0xc0}}}};
    static std::atomic<uint64_t> checkedFor{0};
    if(checkedFor.load(std::memory_order_acquire)!=s.base){
        std::array<unsigned,3> counts{};
        for(auto section:s.sections)if(section.executable){
            if(section.size>128*1024*1024)throw std::runtime_error("camera stack code size cap");
            std::vector<uint8_t> code(section.size);
            if(!s.readOnce(section.address,code.data(),code.size()))throw std::runtime_error("camera stack code unreadable");
            for(unsigned k=0;k<entries.size();++k){auto& e=entries[k];auto at=code.begin();
                while((at=std::search(at,code.end(),e.bytes.begin(),e.bytes.end()))!=code.end()){
                    ++counts[k];
                    if(section.address+size_t(at-code.begin())!=s.base+e.rva)throw std::runtime_error("camera stack signature moved/duplicated");
                    ++at;}}
        }
        for(auto n:counts)if(n!=1)throw std::runtime_error("camera stack signature missing/ambiguous");
        checkedFor.store(s.base,std::memory_order_release);
    }
    // Class checks: CameraEntity and CameraEntityResource vtables carry their pinned type getters in slot 0, and the
    // third-person component's type record names its class.
    uint64_t g=0;
    if(!q(s,s.base+CameraVtable,g)||g!=s.base+0x242daf0||!q(s,s.base+CameraResourceVtable,g)||g!=s.base+0x2429c60
       ||!q(s,s.base+ThirdPersonType+0x40,g)||g!=s.base+0x3f2b0d8||!q(s,s.base+DSThirdPersonType+0x40,g)||g!=s.base+0x3d66f80)
        throw std::runtime_error("camera stack classes differ from pinned image");
    if(!q(s,s.base+SystemAssetsVtable,g)||g!=s.base+0x37cc350||!q(s,s.base+ThirdPersonResourceVtable,g)||g!=s.base+0x36abab0
       ||!q(s,s.base+DSThirdPersonResourceVtable,g)||g!=s.base+0x26471f0)
        throw std::runtime_error("camera resource classes differ from pinned image");
    if(!q(s,s.base+FlyoverCameraVtable,g)||g!=s.base+0x34f6da0||!q(s,s.base+FlyoverResourceVtable,g)||g!=s.base+0x34f6dc0)
        throw std::runtime_error("flyover camera classes differ from pinned image");
    using ActivateFn=void(*)(uint64_t,uint64_t,float,int,int);
    using DeactivateFn=void(*)(uint64_t,uint64_t,float,int);
    auto activate=reinterpret_cast<ActivateFn>(s.base+ActivateCameraRva);
    auto deactivate=reinterpret_cast<DeactivateFn>(s.base+DeactivateCameraRva);
    // The creator, transform write and removal of the shown bodies (signature-checked there); one instance per
    // camera made, so its identity check covers exactly the mod's camera.
    auto made=std::make_shared<puppet::Api>(puppet::nativeApi(s));
    struct Mine{uint64_t camera=0,resourceRef=0,vtable=0;};auto mine=std::make_shared<Mine>();
    auto* sp=&s;
    const uint64_t slot=s.base+PlayerManagerSlot,camVt=s.base+CameraVtable,resVt=s.base+CameraResourceVtable,third0=s.base+ThirdPersonType,third1=s.base+DSThirdPersonType;
    const std::vector<uint64_t> third={third0,third1};
    StackApi api;
    api.player=[sp,slot](uint64_t porter){return findPlayer(*sp,slot,porter);};
    api.live=[sp,slot](uint64_t player){return playerLive(*sp,slot,player);};
    api.stack=[sp](uint64_t player){return readStack(*sp,player);};
    auto ours=[sp,camVt,mine](uint64_t cam){
        uint64_t vt=0,ref=0;uint8_t mode=0xff;
        return cam&&cam==mine->camera&&q(*sp,cam,vt)&&vt==mine->vtable&&(vt==camVt||vt==sp->base+FlyoverCameraVtable)
            &&q(*sp,cam+0x58,ref)&&ref==mine->resourceRef
            &&sp->read(cam+CameraModeOffset,&mode,1)&&mode==0;};
    api.ours=ours;
    const std::vector<uint64_t> thirdResources={s.base+ThirdPersonResourceVtable,s.base+DSThirdPersonResourceVtable};
    const uint64_t assetsSlot=s.base+SystemAssetsSlot,assetsVt=s.base+SystemAssetsVtable;
    api.make=[sp,made,mine,camVt,resVt,third,thirdResources,assetsSlot,assetsVt](uint64_t player,const puppet::Transform& at)->uint64_t{
        auto st=readStack(*sp,player);if(!st)return 0;
        // Sources, in order: a plain camera on the stack (none in play so far), then the system assets' camera resource.
        std::vector<uint64_t> sources;
        for(uint64_t tpl:plainCameras(*sp,*st,camVt,third))if(auto r=made->resource(tpl))sources.push_back(r);
        {uint64_t assets=0,vt=0,res=0;
         if(q(*sp,assetsSlot,assets)&&assets&&q(*sp,assets,vt)&&vt==assetsVt&&q(*sp,assets+SystemAssetsCamera,res)&&res)sources.push_back(res);}
        const uint64_t flyResVt=sp->base+FlyoverResourceVtable,flyVt=sp->base+FlyoverCameraVtable;
        for(uint64_t res:sources){
            // The class the resource makes: a CameraEntity from a CameraEntityResource, a FlyoverCameraEntity from the
            // flyover one (accepted only without component resources).
            uint64_t rvt=0;if(!q(*sp,res,rvt))continue;
            const bool flyover=rvt==flyResVt;
            if(!(flyover?plainResource(*sp,res,flyResVt,thirdResources,0):plainResource(*sp,res,resVt,thirdResources)))continue;
            const uint64_t wantVt=flyover?flyVt:camVt;
            uint64_t cam=0;
            try{cam=made->create(res,at);}catch(const std::exception&){cam=0;}
            if(!cam)continue;
            uint64_t cvt=0,ref=0,parent=1;uint8_t mode=0xff;auto thirdOn=hasAnyComponent(*sp,cam,third);
            if(q(*sp,cam,cvt)&&cvt==wantVt&&q(*sp,cam+0x58,ref)&&ref&&sp->read(cam+CameraModeOffset,&mode,1)&&mode==0&&thirdOn&&!*thirdOn
               &&sp->read(cam+puppet::ParentOffset,&parent,8)&&parent==0){
                *mine={cam,ref,cvt};return cam;}
            try{made->remove(cam);}catch(const std::exception&){}
        }
        return 0;
    };
    api.push=[activate](uint64_t player,uint64_t cam){activate(player,cam,0.f,0,-1);};
    api.pop=[deactivate](uint64_t player,uint64_t cam){deactivate(player,cam,0.f,0);};
    api.write=[made,ours](uint64_t cam,const puppet::Transform& t){
        if(!finiteTransform(t)||!ours(cam))return false;
        try{made->place(cam,t);return true;}catch(const std::exception&){return false;}};
    api.read=[sp](uint64_t cam){return puppet::readEntityPose(*sp,cam);};
    api.remove=[made,mine,gameThread](uint64_t cam){
        if(cam!=mine->camera)return;
        if(gameThread&&!gameThread())return;   // left for the game: only the game thread queues an entity removal
        try{made->remove(cam);}catch(const std::exception&){}
        *mine={};};
    return api;
#endif
}

#ifdef _WIN32
namespace {
std::mutex inputLock;
InputSample queuedInput{};
HHOOK inputHook=nullptr;
std::atomic<bool> inputTaking{false};
constexpr USHORT MouseUpMask=RI_MOUSE_LEFT_BUTTON_UP|RI_MOUSE_RIGHT_BUTTON_UP|RI_MOUSE_MIDDLE_BUTTON_UP|RI_MOUSE_BUTTON_4_UP|RI_MOUSE_BUTTON_5_UP;
LRESULT CALLBACK onSpectateMessage(int code,WPARAM removing,LPARAM l){
    if(code==HC_ACTION&&removing==PM_REMOVE&&inputTaking.load(std::memory_order_acquire)){
        auto* m=reinterpret_cast<MSG*>(l);
        if(m->message==WM_INPUT){
            RAWINPUT in{};UINT size=sizeof in;
            if(GetRawInputData(reinterpret_cast<HRAWINPUT>(m->lParam),RID_INPUT,&in,&size,sizeof(RAWINPUTHEADER))!=UINT(-1)){
                if(in.header.dwType==RIM_TYPEKEYBOARD){
                    // Key-up always reaches the game so keys held on entry release cleanly.
                    if(!(in.data.keyboard.Flags&RI_KEY_BREAK)){
                        if(in.data.keyboard.VKey==VK_ESCAPE){std::lock_guard<std::mutex> g(inputLock);queuedInput.escape=true;}
                        m->message=WM_NULL;
                    }
                }else if(in.header.dwType==RIM_TYPEMOUSE){
                    // Mouse button-ups always pass through so held grips/aim release cleanly.
                    if(!(in.data.mouse.usButtonFlags&MouseUpMask)){
                        if(!(in.data.mouse.usFlags&MOUSE_MOVE_ABSOLUTE)&&(in.data.mouse.lLastX||in.data.mouse.lLastY)){
                            std::lock_guard<std::mutex> g(inputLock);
                            queuedInput.mouseDx=std::clamp(queuedInput.mouseDx+int32_t(in.data.mouse.lLastX),-4000,4000);
                            queuedInput.mouseDy=std::clamp(queuedInput.mouseDy+int32_t(in.data.mouse.lLastY),-4000,4000);
                        }
                        m->message=WM_NULL;
                    }
                }
            }
        }else if(m->message==WM_KEYDOWN||m->message==WM_SYSKEYDOWN||m->message==WM_CHAR||m->message==WM_SYSCHAR||m->message==WM_DEADCHAR){
            if(m->message==WM_KEYDOWN&&m->wParam==VK_ESCAPE){std::lock_guard<std::mutex> g(inputLock);queuedInput.escape=true;}
            m->message=WM_NULL;
        }else if(m->message==WM_LBUTTONDOWN||m->message==WM_RBUTTONDOWN||m->message==WM_MBUTTONDOWN||m->message==WM_XBUTTONDOWN||m->message==WM_MOUSEWHEEL||m->message==WM_MOUSEHWHEEL){
            m->message=WM_NULL;
        }
    }
    return CallNextHookEx(nullptr,code,removing,l);
}
}
InputGate nativeInput(){
    InputGate g;
    g.take=[]{
        HWND front=GetForegroundWindow();DWORD pid=0;DWORD thread=front?GetWindowThreadProcessId(front,&pid):0;
        {std::lock_guard<std::mutex> lk(inputLock);queuedInput={};}
        if(thread&&pid==GetCurrentProcessId()&&!inputHook){
            HMODULE self=nullptr;
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&onSpectateMessage),&self);
            inputHook=SetWindowsHookExW(WH_GETMESSAGE,onSpectateMessage,self,thread);
        }
        inputTaking.store(true,std::memory_order_release);
        return true;
    };
    g.give=[]{
        inputTaking.store(false,std::memory_order_release);
        if(inputHook){UnhookWindowsHookEx(inputHook);inputHook=nullptr;}
        std::lock_guard<std::mutex> lk(inputLock);queuedInput={};
    };
    g.poll=[]{
        std::lock_guard<std::mutex> lk(inputLock);
        InputSample s=queuedInput;queuedInput={};
        return s;
    };
    return g;
}
#else
InputGate nativeInput(){
    InputGate g;
    g.take=[]{return true;};
    g.give=[]{};
    g.poll=[]{return InputSample{};};
    return g;
}
#endif
}
