#include "overlay.h"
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
#endif
namespace mod::overlay {
namespace {
std::mutex lock;std::shared_ptr<const Scene> scene;Camera view;std::string why;   // lock: held for a copy only
std::atomic<uint64_t> drawnAt{0};std::atomic<bool> on{false};
uint64_t ms(){return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
}
void publish(std::shared_ptr<const Scene> s){std::lock_guard<std::mutex> g(lock);on=bool(s);scene=std::move(s);}
void camera(const Camera& c){std::lock_guard<std::mutex> g(lock);view=c;}
bool drawing(){const auto at=drawnAt.load();return at&&ms()<at+1500;}
std::string trouble(){std::lock_guard<std::mutex> g(lock);return why;}
std::array<double,3> project(const Camera& c,const Vec3& p,double w,double h){
    const double dx=p[0]-c.at[0],dy=p[1]-c.at[1],dz=p[2]-c.at[2];const auto& r=c.rotation;
    const double x=dx*r[0]+dy*r[1]+dz*r[2],z=dx*r[3]+dy*r[4]+dz*r[5],y=dx*r[6]+dy*r[7]+dz*r[8];
    const double f=w/2/std::tan(double(c.fov)*3.14159265358979/360);
    return {w/2+(z>0?x/z*f:0),h/2-(z>0?y/z*f:0),z};
}
#ifdef _WIN32
namespace {
constexpr double Near=0.3;
struct Buffer { ID3D12CommandAllocator* allocator=nullptr;ID3D12Resource* target=nullptr;D3D12_CPU_DESCRIPTOR_HANDLE rtv{};UINT64 fence=0; };
struct Gpu {   // the present thread's own
    IDXGISwapChain3* chain=nullptr;ID3D12CommandQueue* queue=nullptr;ID3D12Device* device=nullptr;
    ID3D12DescriptorHeap *rtvs=nullptr,*srvs=nullptr;ID3D12GraphicsCommandList* list=nullptr;ID3D12Fence* fence=nullptr;UINT64 value=0;
    std::vector<Buffer> buffers;DXGI_FORMAT format=DXGI_FORMAT_UNKNOWN;UINT w=0,h=0;std::vector<int> freeSrv;UINT srvStep=0;bool ready=false,failed=false;ImFont* font=nullptr;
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
    gpu.font=io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf",20);if(!gpu.font)gpu.font=io.Fonts->AddFontDefault();
    ImGui_ImplDX12_InitInfo n;n.Device=gpu.device;n.CommandQueue=queue;n.NumFramesInFlight=int(d.BufferCount);n.RTVFormat=gpu.format;n.SrvDescriptorHeap=gpu.srvs;
    n.SrvDescriptorAllocFn=[](ImGui_ImplDX12_InitInfo*,D3D12_CPU_DESCRIPTOR_HANDLE* c,D3D12_GPU_DESCRIPTOR_HANDLE* g){
        const int i=gpu.freeSrv.empty()?0:gpu.freeSrv.back();if(!gpu.freeSrv.empty())gpu.freeSrv.pop_back();
        *c=gpu.srvs->GetCPUDescriptorHandleForHeapStart();c->ptr+=SIZE_T(i)*gpu.srvStep;*g=gpu.srvs->GetGPUDescriptorHandleForHeapStart();g->ptr+=UINT64(i)*gpu.srvStep;};
    n.SrvDescriptorFreeFn=[](ImGui_ImplDX12_InitInfo*,D3D12_CPU_DESCRIPTOR_HANDLE c,D3D12_GPU_DESCRIPTOR_HANDLE){
        gpu.freeSrv.push_back(int((c.ptr-gpu.srvs->GetCPUDescriptorHandleForHeapStart().ptr)/gpu.srvStep));};
    if(!ImGui_ImplDX12_Init(&n)||!ImGui_ImplDX12_CreateDeviceObjects()){fail("the drawing library did not start (shaders or root signature)");return false;}
    return true;
}
struct Pen {
    ImDrawList* d;const Camera& c;double w,h;float s;
    // A segment in the world, cut at the camera.
    void segment(Vec3 a,Vec3 b,uint32_t color,float width){
        auto depth=[&](const Vec3& p){return (p[0]-c.at[0])*c.rotation[3]+(p[1]-c.at[1])*c.rotation[4]+(p[2]-c.at[2])*c.rotation[5];};
        const double da=depth(a),db=depth(b);if(da<Near&&db<Near)return;
        auto cut=[&](Vec3& p,const Vec3& q,double dp,double dq){const double t=(Near-dp)/(dq-dp);for(int i=0;i<3;++i)p[i]+=(q[i]-p[i])*t;};
        if(da<Near)cut(a,b,da,db);else if(db<Near)cut(b,a,db,da);
        const auto p=project(c,a,w,h),q=project(c,b,w,h);d->AddLine({float(p[0]),float(p[1])},{float(q[0]),float(q[1])},color,width*s);}
    void text(float x,float y,float size,uint32_t color,const std::string& t,float align=0){
        const auto m=gpu.font->CalcTextSizeA(size,4096,0,t.c_str());x-=m.x*align;
        d->AddText(gpu.font,size,{x+1.5f*s,y+1.5f*s},0xc0000000,t.c_str());d->AddText(gpu.font,size,{x,y},color,t.c_str());}
    float width(float size,const std::string& t){return gpu.font->CalcTextSizeA(size,4096,0,t.c_str()).x;}
};
void draw(const Scene& s,const Camera& c){
    const float k=float(gpu.h)/1080.f;Pen p{ImGui::GetBackgroundDrawList(),c,double(gpu.w),double(gpu.h),k};auto* d=p.d;
    for(auto& r:s.rings){const int n=r.radius>60?96:48;Vec3 last{};
        for(int i=0;i<=n;++i){const double a=i*6.283185307179586/n;const Vec3 at{r.at[0]+r.radius*std::cos(a),r.at[1]+r.radius*std::sin(a),r.at[2]};if(i)p.segment(last,at,r.color,r.width);last=at;}}
    for(auto& l:s.lines)for(size_t i=1;i<l.points.size()+(l.closed?1:0);++i)p.segment(l.points[i-1],l.points[i%l.points.size()],l.color,l.width);
    for(auto& l:s.labels){const auto at=project(c,l.at,p.w,p.h);if(at[2]<Near)continue;
        const float size=(at[2]<150?22.f:18.f)*k,m=p.width(size,l.text)/2+8*k;const ImVec2 o{float(at[0]),float(at[1])-size-10*k};
        d->AddRectFilled({o.x-m,o.y-3*k},{o.x+m,o.y+size+5*k},0xb0201810,5*k);p.text(o.x,o.y,size,l.color,l.text,0.5f);}
    const float cx=float(gpu.w)/2,cy=float(gpu.h)/2;const uint32_t ink=s.ready?0xffffe6a0:0xa0ffffff;
    d->AddCircle({cx,cy},11*k,0x90000000,24,4*k);d->AddCircle({cx,cy},11*k,ink,24,2*k);d->AddCircleFilled({cx,cy},2.5f*k,ink);
    if(!s.action.empty())p.text(cx,cy+24*k,24*k,ink,s.action,0.5f);
    if(!s.title.empty())p.text(40*k,32*k,26*k,0xffffffff,s.title);
    if(!s.rules.empty())p.text(40*k,66*k,20*k,0xffffe6a0,s.rules);
    if(!s.say.empty()){const float m=p.width(24*k,s.say)/2+16*k;d->AddRectFilled({cx-m,90*k},{cx+m,130*k},s.good?0xd0403018:0xd0202060,6*k);p.text(cx,97*k,24*k,0xffffffff,s.say,0.5f);}
    if(!s.asks.empty()){const float m=std::max(260*k,p.width(28*k,s.typed+"|")/2+24*k),top=cy-150*k;d->AddRectFilled({cx-m,top},{cx+m,top+96*k},0xf0201810,8*k);d->AddRect({cx-m,top},{cx+m,top+96*k},0xffffe6a0,8*k,0,2*k);
        p.text(cx,top+10*k,20*k,0xffffe6a0,s.asks,0.5f);p.text(cx,top+44*k,28*k,0xffffffff,s.typed+(ms()/500%2?"|":" "),0.5f);}
    // What is in the hand, with its neighbours, and under it the buttons.
    const float y=float(gpu.h)-118*k;const float half=p.width(30*k,s.item)/2+26*k;
    if(!s.item.empty()){d->AddRectFilled({cx-half,y-8*k},{cx+half,y+38*k},0xc0302418,8*k);d->AddRect({cx-half,y-8*k},{cx+half,y+38*k},0xffffe6a0,8*k,0,2*k);
        p.text(cx,y,30*k,0xffffffff,s.item,0.5f);p.text(cx-half-24*k,y+4*k,22*k,0xa0ffffff,s.before,1);p.text(cx+half+24*k,y+4*k,22*k,0xa0ffffff,s.after);}
    if(!s.categories.empty()){float all=0;for(auto& c:s.categories)all+=p.width(20*k,c)+28*k;float at=cx-all/2+14*k;
        for(size_t i=0;i<s.categories.size();++i){const bool open=i==s.category;const float cw=p.width(20*k,s.categories[i]);
            p.text(at,y-44*k,20*k,open?0xffffe6a0:0x90ffffff,s.categories[i]);if(open)d->AddLine({at,y-18*k},{at+cw,y-18*k},0xffffe6a0,2*k);at+=cw+28*k;}}
    float total=0;const float ks=19*k;for(auto& b:s.keys)total+=p.width(ks,b.first)+p.width(ks,b.second)+40*k;
    float x=cx-total/2;const float ky=float(gpu.h)-54*k;
    for(auto& b:s.keys){const float kw=p.width(ks,b.first);d->AddRectFilled({x,ky-3*k},{x+kw+14*k,ky+ks+5*k},0xe0f0f0f0,4*k);d->AddText(gpu.font,ks,{x+7*k,ky},0xff201810,b.first.c_str());
        p.text(x+kw+20*k,ky,ks,0xffffffff,b.second);x+=kw+p.width(ks,b.second)+40*k;}
}
void present(IDXGISwapChain* chain,ID3D12CommandQueue* queue){
    if(!on.load(std::memory_order_acquire)||gpu.failed||!queue)return;
    std::shared_ptr<const Scene> s;Camera c;{std::unique_lock<std::mutex> g(lock,std::try_to_lock);if(!g.owns_lock())return;s=scene;c=view;}
    if(!s)return;
    if(!gpu.ready){if(!start(chain,queue)){gpu.failed=true;return;}gpu.ready=true;}
    if(!gpu.w&&!targets()){dropTargets();fail("no back buffers");return;}
    auto& b=gpu.buffers[gpu.chain->GetCurrentBackBufferIndex()%gpu.buffers.size()];
    if(b.fence&&gpu.fence->GetCompletedValue()<b.fence)return;   // never wait for the GPU
    ImGui_ImplDX12_NewFrame();auto& io=ImGui::GetIO();io.DisplaySize={float(gpu.w),float(gpu.h)};io.DeltaTime=1/60.f;ImGui::NewFrame();
    draw(*s,c);ImGui::Render();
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
