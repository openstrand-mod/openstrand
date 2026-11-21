#include "quickchat.h"
#include <algorithm>
#include <cmath>
#include <mutex>
#ifdef _WIN32
#include <windows.h>
#include <atomic>
#endif
namespace mod::quickchat {
const char* const Lines[Count]={
    "Ready",
    "Wait for me",
    "Over here",
    "Come look at this",
    "Thanks",
    "Need cargo help",
    "BTs here",
    "Going to the next knot",
};
const char* line(unsigned oneBased){return oneBased>=1&&oneBased<=Count?Lines[oneBased-1]:nullptr;}
std::u16string wideLine(unsigned oneBased){
    const char* s=line(oneBased);if(!s)return {};
    std::u16string out;for(const unsigned char* p=reinterpret_cast<const unsigned char*>(s);*p;++p)out.push_back(char16_t(*p));
    return out;
}
unsigned octant(double dx,double dy,double deadzone){
    if(!std::isfinite(dx)||!std::isfinite(dy))return 0;
    const double r2=dx*dx+dy*dy;
#ifndef MUTANT_QUICKCHAT_DEADZONE
    if(r2<deadzone*deadzone||r2==0)return 0;
#else
    (void)deadzone;if(r2==0)return 0;
#endif
    constexpr double Pi=3.14159265358979323846,TwoPi=2.*Pi,Step=Pi/4.;
    double a=std::atan2(dx,dy)+Pi/8.;
    if(a<0)a+=TwoPi;
    if(a>=TwoPi)a-=TwoPi;
    unsigned sector=unsigned(std::floor(a/Step))%unsigned(Count);
    return sector+1;
}
std::u16string body(unsigned selected){
    std::u16string out;
    for(unsigned i=1;i<=Count;++i){
        if(i>1)out+=u'\n';
        out+=(i==selected?u"> ":u"  ");
        out+=char16_t(u'0'+i);
        out+=u"  ";
        out+=wideLine(i);
    }
    return out;
}
std::u16string tagText(const std::u16string& base,unsigned oneBased){
    auto text=wideLine(oneBased);
    if(text.empty())return base;
    return base+u": "+text;
}
void Wheel::draw(){
    if(hud_.show)hud_.show(Title,body(selected_));
    drawn_=selected_;
}
void Wheel::close(){
    if(!open_)return;
    open_=false;selected_=0;drawn_=99;mouseX_=mouseY_=0;
    if(hud_.hide)hud_.hide();
    if(log_)log_("QUICKCHAT closed\n");
}
unsigned Wheel::tick(uint64_t now,const Input& in){
    auto applyPick=[&]{
#ifndef MUTANT_QUICKCHAT_DIGIT
        if(in.digit>=1&&in.digit<=Count){selected_=in.digit;mouseX_=mouseY_=0;return;}
#endif
#ifndef MUTANT_QUICKCHAT_STICK
        if(unsigned s=octant(in.stickX,in.stickY,StickDeadzone)){selected_=s;mouseX_=mouseY_=0;return;}
#endif
#ifndef MUTANT_QUICKCHAT_MOUSE
        if(std::isfinite(in.mouseDx)&&std::isfinite(in.mouseDy)&&(in.mouseDx!=0||in.mouseDy!=0)){
            mouseX_+=in.mouseDx;mouseY_-=in.mouseDy;   // screen +y is down, wheel +y is up
            double r=std::hypot(mouseX_,mouseY_);
            if(r>MouseCap){mouseX_=mouseX_*MouseCap/r;mouseY_=mouseY_*MouseCap/r;}
            if(unsigned m=octant(mouseX_,mouseY_,MouseDeadzone))selected_=m;
        }
#endif
    };
    if(!open_){
        if(waitRelease_){if(!in.held)waitRelease_=false;return 0;}
        if(!in.held||!in.allowed)return 0;
        selected_=0;mouseX_=mouseY_=0;applyPick();
        if(!hud_.show||!hud_.show(Title,body(selected_)))return 0;
        open_=true;drawn_=selected_;
        if(log_)log_("QUICKCHAT opened\n");
        return 0;
    }
#ifndef MUTANT_QUICKCHAT_EVENT
    if(!in.allowed){close();waitRelease_=in.held;return 0;}
#endif
#ifndef MUTANT_QUICKCHAT_CANCEL
    if(in.cancel){close();waitRelease_=in.held;return 0;}
#endif
    if(in.held){
        applyPick();
        if(selected_!=drawn_){
#ifndef MUTANT_QUICKCHAT_REDRAW
            if(hud_.hide)hud_.hide();
#endif
            draw();
        }
        return 0;
    }
    const unsigned picked=selected_;
    close();
    if(!picked)return 0;
#ifndef MUTANT_QUICKCHAT_COOLDOWN
    if(sentOnce_&&now>=lastSent_&&now-lastSent_<CooldownMs){
        if(log_)log_("QUICKCHAT held: cooldown\n");
        return 0;
    }
#else
    (void)now;
#endif
    sentOnce_=true;lastSent_=now;++sent_;
    return picked;
}

void Bubbles::expire(uint64_t now){
#ifndef MUTANT_QUICKCHAT_EXPIRE
    for(auto it=live_.begin();it!=live_.end();){
        if(now<it->second.since||now-it->second.since>=BubbleMs)it=live_.erase(it);
        else ++it;
    }
#else
    (void)now;
#endif
}
bool Bubbles::take(uint64_t sender,uint32_t serial,unsigned phrase,uint64_t now){
    if(!sender||!serial)return false;
#ifndef MUTANT_QUICKCHAT_RANGE
    if(phrase<1||phrase>Count)return false;
#endif
    const auto key=std::make_pair(sender,serial);
#ifndef MUTANT_QUICKCHAT_DEDUPE
    if(std::find(seen_.begin(),seen_.end(),key)!=seen_.end())return false;
#endif
    seen_.push_back(key);if(seen_.size()>Remembered)seen_.pop_front();
    expire(now);
    live_[sender]={phrase,now};
    return true;
}
std::optional<unsigned> Bubbles::active(uint64_t sender,uint64_t now){
    expire(now);
    auto it=live_.find(sender);
    if(it==live_.end())return std::nullopt;
    return it->second.phrase;
}
void Bubbles::keep(const std::set<uint64_t>& ids){
#ifndef MUTANT_QUICKCHAT_FORGET
    for(auto it=live_.begin();it!=live_.end();)it=ids.count(it->first)?std::next(it):live_.erase(it);
#else
    (void)ids;
#endif
}
size_t Bubbles::shown(uint64_t now){expire(now);return live_.size();}

#ifdef _WIN32
namespace {
std::mutex inputLock;double accDx=0,accDy=0;unsigned accDigit=0;bool accCancel=false;
HHOOK wheelHook=nullptr;std::atomic<bool> wheelActive{false};
struct XGamepad { uint16_t buttons; uint8_t lt,rt; int16_t lx,ly,rx,ry; };
struct XState { uint32_t packet; XGamepad pad; };
using XInputGetStateFn=DWORD(WINAPI*)(DWORD,XState*);
LRESULT CALLBACK onWheelMessage(int code,WPARAM removing,LPARAM l){
    if(code==HC_ACTION&&removing==PM_REMOVE&&wheelActive.load(std::memory_order_acquire)){
        auto* m=reinterpret_cast<MSG*>(l);
        if(m->message==WM_INPUT){
            RAWINPUT in;UINT size=sizeof in;
            if(GetRawInputData(reinterpret_cast<HRAWINPUT>(m->lParam),RID_INPUT,&in,&size,sizeof(RAWINPUTHEADER))!=UINT(-1)){
                if(in.header.dwType==RIM_TYPEMOUSE){
                    if(!(in.data.mouse.usFlags&MOUSE_MOVE_ABSOLUTE)&&(in.data.mouse.lLastX||in.data.mouse.lLastY)){
                        std::lock_guard<std::mutex> g(inputLock);
                        accDx+=double(in.data.mouse.lLastX);accDy+=double(in.data.mouse.lLastY);
                    }
                    // Swallow pure motion while the wheel is open so the camera stays still; never swallow button releases.
                    if(in.data.mouse.usButtonFlags==0)m->message=WM_NULL;
                }else if(in.header.dwType==RIM_TYPEKEYBOARD&&!(in.data.keyboard.Flags&RI_KEY_BREAK)){
                    const unsigned vk=in.data.keyboard.VKey;
                    if(vk>='1'&&vk<='8'){std::lock_guard<std::mutex> g(inputLock);accDigit=vk-'0';m->message=WM_NULL;}
                    else if(vk>=VK_NUMPAD1&&vk<=VK_NUMPAD8){std::lock_guard<std::mutex> g(inputLock);accDigit=vk-VK_NUMPAD0;m->message=WM_NULL;}
                    else if(vk==VK_ESCAPE){std::lock_guard<std::mutex> g(inputLock);accCancel=true;m->message=WM_NULL;}
                }
            }
        }else if(m->message==WM_KEYDOWN||m->message==WM_SYSKEYDOWN||m->message==WM_CHAR){
            const unsigned vk=unsigned(m->wParam);
            if((vk>='1'&&vk<='8')||(vk>=VK_NUMPAD1&&vk<=VK_NUMPAD8)||vk==VK_ESCAPE)m->message=WM_NULL;
        }
    }
    return CallNextHookEx(nullptr,code,removing,l);
}
bool windowFocused(){
    HWND front=GetForegroundWindow();DWORD pid=0;if(!front)return false;
    GetWindowThreadProcessId(front,&pid);return pid==GetCurrentProcessId();
}
}
NativeInput nativeInput(){
    NativeInput n;
    n.setActive=[](bool on){
        {std::lock_guard<std::mutex> g(inputLock);accDx=accDy=0;accDigit=0;accCancel=false;}
        if(on){
            HWND front=GetForegroundWindow();DWORD pid=0;DWORD thread=front?GetWindowThreadProcessId(front,&pid):0;
            if(thread&&pid==GetCurrentProcessId()&&!wheelHook){
                HMODULE self=nullptr;GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCWSTR>(&onWheelMessage),&self);
                wheelHook=SetWindowsHookExW(WH_GETMESSAGE,onWheelMessage,self,thread);}
            wheelActive.store(true,std::memory_order_release);
        }else{
            wheelActive.store(false,std::memory_order_release);
            if(wheelHook){UnhookWindowsHookEx(wheelHook);wheelHook=nullptr;}
        }
    };
    n.pollMouseAndKeys=[](double& dx,double& dy,unsigned& digit,bool& cancel){
        std::lock_guard<std::mutex> g(inputLock);
        dx=accDx;dy=accDy;digit=accDigit;cancel=accCancel;
        accDx=accDy=0;accDigit=0;accCancel=false;
    };
    n.pollStick=[](double& sx,double& sy){
        sx=sy=0;if(!windowFocused())return;
        // Read through the xinput1_4.dll the game already loaded (never LoadLibrary).
        HMODULE mod=GetModuleHandleW(L"xinput1_4.dll");if(!mod)return;
        auto fn=reinterpret_cast<XInputGetStateFn>(reinterpret_cast<void*>(GetProcAddress(mod,"XInputGetState")));if(!fn)return;
        XState st{};if(fn(0,&st)!=0)return;
        sx=std::clamp(double(st.pad.rx)/32767.,-1.,1.);sy=std::clamp(double(st.pad.ry)/32767.,-1.,1.);
    };
    return n;
}
#else
NativeInput nativeInput(){
    NativeInput n;
    n.setActive=[](bool){};
    n.pollMouseAndKeys=[](double& dx,double& dy,unsigned& digit,bool& cancel){dx=dy=0;digit=0;cancel=false;};
    n.pollStick=[](double& sx,double& sy){sx=sy=0;};
    return n;
}
#endif
}
