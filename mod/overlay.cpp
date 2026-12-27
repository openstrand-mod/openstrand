#include "overlay.h"
#include "../common/tongue.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include "../vendor/imgui/imgui.h"
#include "../vendor/imgui/imgui_impl_dx12.h"
#include "overlay_ui.h"
#endif
namespace mod::overlay {
namespace {
std::mutex lock;std::shared_ptr<const Scene> scene;Camera view;uint64_t viewAt=0;std::string why;   // lock: held for a copy only
std::atomic<unsigned> needed{0};std::atomic<uint64_t> drawnAt{0};std::atomic<bool> on{false};std::atomic<uint64_t> sized{0};
uint64_t ms(){return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
}
void publish(std::shared_ptr<const Scene> s){
    if(s){if(common::tongue::foreign()){auto t=std::make_shared<Scene>(*s);speak(*t);s=std::move(t);}needed.fetch_or(scriptsOf(*s)|common::tongue::scriptsOf(common::tongue::code()));}
    std::lock_guard<std::mutex> g(lock);on=bool(s);scene=std::move(s);}
unsigned scripts(){return needed.load();}
void camera(const Camera& c){std::lock_guard<std::mutex> g(lock);view=c;viewAt=ms();}
void aged(Camera& c,uint64_t since){
#ifndef MUTANT_ARENA_FLAME_STAYS
    if(since>CameraFreshMs){c.flames.clear();c.cords.clear();}
#endif
}
namespace { std::atomic<float> cursorX{-1},cursorY{-1}; }
void cursor(float x,float y){cursorX.store(x);cursorY.store(y);}
std::pair<float,float> cursorNow(){return {cursorX.load(),cursorY.load()};}
double clock(){return double(ms()%86400000)/1000;}
bool drawing(){const auto at=drawnAt.load();return at&&ms()<at+1500;}
std::pair<unsigned,unsigned> size(){const auto v=sized.load();return {unsigned(v>>32),unsigned(v&0xffffffff)};}
std::string trouble(){std::lock_guard<std::mutex> g(lock);return why;}
std::array<double,3> project(const Camera& c,const Vec3& p,double w,double h){
    const double dx=p[0]-c.at[0],dy=p[1]-c.at[1],dz=p[2]-c.at[2];const auto& r=c.rotation;
    const double x=dx*r[0]+dy*r[1]+dz*r[2],z=dx*r[3]+dy*r[4]+dz*r[5],y=dx*r[6]+dy*r[7]+dz*r[8];
    const double f=w/2/std::tan(double(c.fov)*3.14159265358979/360);
    return {w/2+(z>0?x/z*f:0),h/2-(z>0?y/z*f:0),z};
}
std::optional<Pointer> pointer(const Camera& c,const Vec3& p,double w,double h){
    const auto s=project(c,p,w,h);
#ifndef MUTANT_ARENA_POINTER_CARD
    const bool card=s[1]<h*.11&&s[0]>w*.27&&s[0]<w*.63;   // the run's own card is there, and he sees nothing behind it
#else
    const bool card=false;
#endif
    if(s[2]>.25&&s[0]>w*.03&&s[0]<w*.97&&s[1]>h*.04&&s[1]<h*.95&&!card)return std::nullopt;
    const double dx=p[0]-c.at[0],dy=p[1]-c.at[1],dz=p[2]-c.at[2];const auto& r=c.rotation;
    double x=dx*r[0]+dy*r[1]+dz*r[2],y=-(dx*r[6]+dy*r[7]+dz*r[8]);
#ifndef MUTANT_ARENA_POINTER_BEHIND
    y+=std::max(0.,-s[2]);
#endif
    const double n=std::hypot(x,y);if(n<1e-6){x=0;y=1;}else{x/=n;y/=n;}
    const double across=w*.42,down=h*.25,t=1/std::hypot(x/across,y/down);
    return Pointer{w/2+x*t,h*.53+y*t,x,y};}
Cover::Cover(const Camera& c,double w,double h){
    const double f=w/2/std::tan(double(c.fov)*3.14159265358979/360);
    for(auto& p:c.solid){
        Flat o;std::vector<At> q;double metres=0;bool front=!p.at.empty();
        for(auto& v:p.at){const auto s=project(c,v,w,h);if(s[2]<.25){front=false;break;}q.push_back({s[0],s[1]});metres+=s[2];}
        if(!front)continue;                                                        // the camera is in it or past it
        o.metres=metres/double(q.size());o.round=double(p.round)*f/o.metres;o.soft=std::max(1.5,.02*f/o.metres);
        // The points' outline, the way round (Andrew's chain); one or two points stay as they are.
        std::sort(q.begin(),q.end());q.erase(std::unique(q.begin(),q.end()),q.end());
        if(q.size()<3)o.hull=q;
        else{auto turn=[](const At& a,const At& b,const At& d){return (b[0]-a[0])*(d[1]-a[1])-(b[1]-a[1])*(d[0]-a[0]);};std::vector<At> k(q.size()*2);size_t n=0;
            for(auto& v:q){while(n>1&&turn(k[n-2],k[n-1],v)<=0)--n;k[n++]=v;}
            for(size_t i=q.size()-1,least=n+1;i-->0;){while(n>=least&&turn(k[n-2],k[n-1],q[i])<=0)--n;k[n++]=q[i];}
            k.resize(n-1);o.hull=std::move(k);}
        const double out=o.round+o.soft;o.x0=o.y0=1e18;o.x1=o.y1=-1e18;for(auto& v:o.hull){o.x0=std::min(o.x0,v[0]-out);o.x1=std::max(o.x1,v[0]+out);o.y0=std::min(o.y0,v[1]-out);o.y1=std::max(o.y1,v[1]+out);}
        if(o.x1<0||o.y1<0||o.x0>w||o.y0>h)continue;
        if(flat_.empty()){x0_=o.x0;y0_=o.y0;x1_=o.x1;y1_=o.y1;}else{x0_=std::min(x0_,o.x0);y0_=std::min(y0_,o.y0);x1_=std::max(x1_,o.x1);y1_=std::max(y1_,o.y1);}
        flat_.push_back(std::move(o));}
}
float Cover::clear(double x,double y,double metres) const {
    double least=1;
    for(auto& p:flat_){
        if(metres<p.metres+.05||x<p.x0||x>p.x1||y<p.y0||y>p.y1)continue;            // nearer than the part, or beside it
        const size_t n=p.hull.size();double d=1e18;bool in=n>2;
        for(size_t i=0;i<n;++i){const auto &a=p.hull[i],&b=p.hull[(i+1)%n];const double bx=b[0]-a[0],by=b[1]-a[1],ax=x-a[0],ay=y-a[1],l=bx*bx+by*by,u=l>0?std::clamp((ax*bx+ay*by)/l,0.,1.):0;
            d=std::min(d,std::hypot(ax-bx*u,ay-by*u));if(bx*ay-by*ax<0)in=false;}
        const double u=in?0:std::clamp((d-p.round)/p.soft,0.,1.);least=std::min(least,u*u*(3-2*u));if(least<=0)break;}
    return float(least);
}
bool Cover::touches(double x0,double y0,double x1,double y1) const {
    if(flat_.empty()||x1<x0_||x0>x1_||y1<y0_||y0>y1_)return false;
    return std::any_of(flat_.begin(),flat_.end(),[&](const Flat& p){return !(x1<p.x0||x0>p.x1||y1<p.y0||y0>p.y1);});
}
std::vector<std::vector<Cover::At>> Cover::outlines() const {
    std::vector<std::vector<At>> out;
    for(auto& p:flat_){std::vector<At> o;for(int i=0;i<32;++i){const double a=i*.19634954,x=std::cos(a),y=std::sin(a);const At* most=&p.hull[0];for(auto& v:p.hull)if(v[0]*x+v[1]*y>(*most)[0]*x+(*most)[1]*y)most=&v;o.push_back({(*most)[0]+x*p.round,(*most)[1]+y*p.round});}out.push_back(std::move(o));}
    return out;
}
std::pair<double,double> Cover::along(const At& a,const At& b) const {
    double from=1,to=0;
    for(auto& p:flat_){double lo=0,hi=1;const double low[2]={p.x0,p.y0},high[2]={p.x1,p.y1};
        for(size_t i=0;i<2;++i){const double d=b[i]-a[i];if(std::fabs(d)<1e-9){if(a[i]<low[i]||a[i]>high[i])lo=2;continue;}const double u=(low[i]-a[i])/d,v=(high[i]-a[i])/d;lo=std::max(lo,std::min(u,v));hi=std::min(hi,std::max(u,v));}
        if(lo<hi){from=std::min(from,lo);to=std::max(to,hi);}}
    return {from,to};
}
#ifdef _WIN32
namespace {
struct Buffer { ID3D12CommandAllocator* allocator=nullptr;ID3D12Resource* target=nullptr;D3D12_CPU_DESCRIPTOR_HANDLE rtv{};UINT64 fence=0; };
struct Gpu {   // the present thread's own
    IDXGISwapChain3* chain=nullptr;ID3D12CommandQueue* queue=nullptr;ID3D12Device* device=nullptr;
    ID3D12DescriptorHeap *rtvs=nullptr,*srvs=nullptr;ID3D12GraphicsCommandList* list=nullptr;ID3D12Fence* fence=nullptr;UINT64 value=0;
    std::vector<Buffer> buffers;DXGI_FORMAT format=DXGI_FORMAT_UNKNOWN;UINT w=0,h=0;std::vector<int> freeSrv;UINT srvStep=0;bool ready=false,failed=false;ui::Fonts fonts;std::string folder;unsigned wide=0;
} gpu;
template<class T> void drop(T*& p){if(p){p->Release();p=nullptr;}}
void fail(const char* what){gpu.failed=true;std::lock_guard<std::mutex> g(lock);why=what;}
void dropTargets(){for(auto& b:gpu.buffers)drop(b.target);gpu.w=gpu.h=0;}
bool targets(){
    DXGI_SWAP_CHAIN_DESC d{};if(FAILED(gpu.chain->GetDesc(&d)))return false;
    const UINT step=gpu.device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);auto at=gpu.rtvs->GetCPUDescriptorHandleForHeapStart();
    for(auto& b:gpu.buffers){if(FAILED(gpu.chain->GetBuffer(UINT(&b-gpu.buffers.data()),IID_PPV_ARGS(&b.target))))return false;
        b.rtv=at;gpu.device->CreateRenderTargetView(b.target,nullptr,at);at.ptr+=step;}
    gpu.w=d.BufferDesc.Width;gpu.h=d.BufferDesc.Height;return gpu.w&&gpu.h;
}
bool start(IDXGISwapChain* chain,ID3D12CommandQueue* queue){
    if(FAILED(chain->QueryInterface(IID_PPV_ARGS(&gpu.chain)))){fail("no IDXGISwapChain3");return false;}
    gpu.queue=queue;queue->AddRef();
    if(FAILED(queue->GetDevice(IID_PPV_ARGS(&gpu.device)))){fail("no device");return false;}
    DXGI_SWAP_CHAIN_DESC d{};gpu.chain->GetDesc(&d);gpu.format=d.BufferDesc.Format;gpu.buffers.resize(d.BufferCount);
    D3D12_DESCRIPTOR_HEAP_DESC r{};r.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;r.NumDescriptors=d.BufferCount;
    D3D12_DESCRIPTOR_HEAP_DESC v{};v.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;v.NumDescriptors=64;v.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if(FAILED(gpu.device->CreateDescriptorHeap(&r,IID_PPV_ARGS(&gpu.rtvs)))||FAILED(gpu.device->CreateDescriptorHeap(&v,IID_PPV_ARGS(&gpu.srvs)))){fail("no descriptor heaps");return false;}
    for(int i=63;i>=0;--i)gpu.freeSrv.push_back(i);
    gpu.srvStep=gpu.device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    for(auto& b:gpu.buffers)if(FAILED(gpu.device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&b.allocator)))){fail("no command allocator");return false;}
    if(FAILED(gpu.device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,gpu.buffers[0].allocator,nullptr,IID_PPV_ARGS(&gpu.list)))||FAILED(gpu.list->Close())
       ||FAILED(gpu.device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&gpu.fence)))){fail("no command list");return false;}
    ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.LogFilename=nullptr;io.ConfigFlags|=ImGuiConfigFlags_NoMouse;
    char windows[MAX_PATH]="C:\\Windows";GetWindowsDirectoryA(windows,sizeof windows);gpu.folder=std::string(windows)+"\\Fonts\\";gpu.fonts=ui::fonts(gpu.folder);
    ImGui_ImplDX12_InitInfo n;n.Device=gpu.device;n.CommandQueue=queue;n.NumFramesInFlight=int(d.BufferCount);n.RTVFormat=gpu.format;n.SrvDescriptorHeap=gpu.srvs;
    n.SrvDescriptorAllocFn=[](ImGui_ImplDX12_InitInfo*,D3D12_CPU_DESCRIPTOR_HANDLE* c,D3D12_GPU_DESCRIPTOR_HANDLE* g){
        const int i=gpu.freeSrv.empty()?0:gpu.freeSrv.back();if(!gpu.freeSrv.empty())gpu.freeSrv.pop_back();
        *c=gpu.srvs->GetCPUDescriptorHandleForHeapStart();c->ptr+=SIZE_T(i)*gpu.srvStep;*g=gpu.srvs->GetGPUDescriptorHandleForHeapStart();g->ptr+=UINT64(i)*gpu.srvStep;};
    n.SrvDescriptorFreeFn=[](ImGui_ImplDX12_InitInfo*,D3D12_CPU_DESCRIPTOR_HANDLE c,D3D12_GPU_DESCRIPTOR_HANDLE){
        gpu.freeSrv.push_back(int((c.ptr-gpu.srvs->GetCPUDescriptorHandleForHeapStart().ptr)/gpu.srvStep));};
    if(!ImGui_ImplDX12_Init(&n)||!ImGui_ImplDX12_CreateDeviceObjects()){fail("the drawing library did not start (shaders or root signature)");return false;}
    return true;
}
void present(IDXGISwapChain* chain,ID3D12CommandQueue* queue){
    if(!on.load(std::memory_order_acquire)||gpu.failed||!queue)return;
    std::shared_ptr<const Scene> s;Camera c;{std::unique_lock<std::mutex> g(lock,std::try_to_lock);if(!g.owns_lock())return;s=scene;c=view;aged(c,ms()-viewAt);}
    if(!s)return;
    if(!gpu.ready){if(!start(chain,queue)){gpu.failed=true;return;}gpu.ready=true;}
    if(!gpu.w&&!targets()){dropTargets();fail("no back buffers");return;}
    auto& b=gpu.buffers[gpu.chain->GetCurrentBackBufferIndex()%gpu.buffers.size()];
    if(b.fence&&gpu.fence->GetCompletedValue()<b.fence)return;   // never wait for the GPU
    if(const unsigned want=overlay::scripts();want&~gpu.wide)ui::widen(gpu.fonts,gpu.folder,want,gpu.wide,common::tongue::code());
    ImGui_ImplDX12_NewFrame();auto& io=ImGui::GetIO();io.DisplaySize={float(gpu.w),float(gpu.h)};io.DeltaTime=1/60.f;ImGui::NewFrame();
    ui::draw(*s,c,float(gpu.w),float(gpu.h),gpu.fonts,clock());ImGui::Render();sized=uint64_t(gpu.w)<<32|gpu.h;
    if(FAILED(b.allocator->Reset())||FAILED(gpu.list->Reset(b.allocator,nullptr))){fail("the command list did not reset");return;}
    D3D12_RESOURCE_BARRIER t{};t.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;t.Transition.pResource=b.target;t.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    t.Transition.StateBefore=D3D12_RESOURCE_STATE_PRESENT;t.Transition.StateAfter=D3D12_RESOURCE_STATE_RENDER_TARGET;gpu.list->ResourceBarrier(1,&t);
    gpu.list->OMSetRenderTargets(1,&b.rtv,FALSE,nullptr);gpu.list->SetDescriptorHeaps(1,&gpu.srvs);ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(),gpu.list);
    std::swap(t.Transition.StateBefore,t.Transition.StateAfter);gpu.list->ResourceBarrier(1,&t);
    if(FAILED(gpu.list->Close())){fail("the command list did not close");return;}
    ID3D12CommandList* lists[]={gpu.list};gpu.queue->ExecuteCommandLists(1,lists);b.fence=++gpu.value;gpu.queue->Signal(gpu.fence,gpu.value);
    drawnAt=ms();
}
}
#endif
}
#ifdef _WIN32
extern "C" {
// The game's present thread, before it shows a picture (kind 0), and before its buffers change size (kind 1).
__declspec(dllexport) void mod_overlay_present(void* chain,void* queue,int kind){
    using namespace mod::overlay;
    try{
        if(kind==1){if(gpu.ready&&gpu.w){for(auto& b:gpu.buffers)if(b.fence&&gpu.fence->GetCompletedValue()<b.fence){HANDLE e=CreateEventW(nullptr,FALSE,FALSE,nullptr);if(e){gpu.fence->SetEventOnCompletion(b.fence,e);WaitForSingleObject(e,500);CloseHandle(e);}}
                dropTargets();}return;}
        present(static_cast<IDXGISwapChain*>(chain),static_cast<ID3D12CommandQueue*>(queue));
    }catch(...){gpu.failed=true;}
}
}
#endif
