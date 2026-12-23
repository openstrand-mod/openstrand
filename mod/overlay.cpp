#include "overlay.h"
#include "../common/tongue.h"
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
std::mutex lock;std::shared_ptr<const Scene> scene;Camera view;std::string why;   // lock: held for a copy only
std::atomic<unsigned> needed{0};std::atomic<uint64_t> drawnAt{0};std::atomic<bool> on{false};std::atomic<uint64_t> sized{0};
uint64_t ms(){return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());}
}
void publish(std::shared_ptr<const Scene> s){
    if(s){if(common::tongue::foreign()){auto t=std::make_shared<Scene>(*s);speak(*t);s=std::move(t);}needed.fetch_or(scriptsOf(*s)|common::tongue::scriptsOf(common::tongue::code()));}
    std::lock_guard<std::mutex> g(lock);on=bool(s);scene=std::move(s);}
unsigned scripts(){return needed.load();}
void camera(const Camera& c){std::lock_guard<std::mutex> g(lock);view=c;}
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
float clear(const Camera& c,const std::vector<Vec3>& bodies,const Vec3& place,double w,double h){
    const auto q=project(c,place,w,h);double least=1;
    for(auto& b:bodies){
        const auto feet=project(c,b,w,h),head=project(c,{b[0],b[1],b[2]+2},w,h);
        if(feet[2]<.5||head[2]<.5||q[2]<feet[2]+.4)continue;                      // behind the camera, or the place is nearer than he is
        const double tall=feet[1]-head[1],wide=tall*.24;                          // a porter with a load on his back
        if(q[1]<feet[1]&&q[1]>head[1]){const double u=std::clamp((std::fabs(q[0]-feet[0])/wide-.8)/.7,0.,1.);least=std::min(least,u*u*(3-2*u));}}
    return float(least);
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
    std::shared_ptr<const Scene> s;Camera c;{std::unique_lock<std::mutex> g(lock,std::try_to_lock);if(!g.owns_lock())return;s=scene;c=view;}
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
