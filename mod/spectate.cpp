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

Controller::Controller(CameraApi camera,InputGate input,HudCaption hud,uint64_t selfId,std::function<void(const std::string&)> log)
    :cameraApi_(std::move(camera)),input_(std::move(input)),hud_(std::move(hud)),selfId_(selfId),log_(std::move(log)){}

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

bool Controller::applyPose(const std::array<double,3>& pos,double yaw){
    if(!active_||!camera_||!porter_||!cameraApi_.write)return false;
    if(!cameraApi_.alive||!cameraApi_.alive(porter_,camera_))return false;
    auto cam=followCamera(pos,yaw,orbitYaw_,orbitPitch_,distance_);
    if(!cam)return false;
    if(!cameraApi_.write(porter_,camera_,*cam))return false;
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
        if(!cameraApi_.find||!cameraApi_.read||!cameraApi_.alive||!cameraApi_.write){
            ++refusals_;
            if(log_)log_("SPECTATE refused: camera API unavailable\n");
            return false;
        }
        const uint64_t cam=cameraApi_.find(local.porter);
        if(!cam){
            ++refusals_;
            if(log_)log_("SPECTATE refused: CameraEntity not found\n");
            notices_.push_back(u"Spectate unavailable: camera not found.");
            return false;
        }
        const auto current=cameraApi_.read(cam);
        if(!finitePose(current)){
            ++refusals_;
            if(log_)log_("SPECTATE refused: camera pose unreadable\n");
            return false;
        }
#ifndef MUTANT_SPECTATE_INPUT
        if(input_.take&&!input_.take()){
            ++refusals_;
            if(log_)log_("SPECTATE refused: could not hold local input\n");
            return false;
        }
        inputHeld_=true;
#endif
        porter_=local.porter;
        camera_=cam;
        savedCamera_=puppet::transform(current);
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
    if(restoreCamera&&camera_&&porter_&&cameraApi_.write){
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
        // 2. CameraEntity identity check.
        const bool camOk=cameraApi_.alive&&cameraApi_.alive(porter_,camera_);
        if(!camOk){
            release("camera lost",false,u"Spectate ended: camera unavailable.");
            pendingId_.reset();
            return;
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
        if(cur&&cur->body!=targetBody_){
            release("target body changed",true,u"Spectate ended: player body changed.");
            return;
        }
#endif
        // 7. The game's camera component moved the camera since the mod's last write: the free camera does not hold.
#ifndef MUTANT_SPECTATE_OVERRIDE
        if(lastWritten_&&cameraApi_.read){
            const auto now=cameraApi_.read(camera_);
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
    if(!cameraApi_.alive||!cameraApi_.alive(porter_,camera_))return false;
#endif
    // If the body pose can be read directly on this frame, follow its exact current position; otherwise keep last.
    std::array<double,3> pos=lastTargetPos_;
    if(targetBody_&&cameraApi_.bodyPose){
        auto p=cameraApi_.bodyPose(targetBody_);
        if(finitePose(p))pos=p.position;
    }
    auto cam=followCamera(pos,lastTargetYaw_,orbitYaw_,orbitPitch_,distance_);
    if(!cam||!cameraApi_.write)return false;
    if(!cameraApi_.write(porter_,camera_,*cam))return false;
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
