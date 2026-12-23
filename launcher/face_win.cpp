#include "face_win.h"
#include "../common/tongue.h"
#include "../vendor/imgui/imgui.h"
#include "../vendor/imgui/imgui_impl_dx11.h"
#include "../vendor/imgui/imgui_impl_win32.h"
#include <d3d11.h>
#include <deque>
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM);
namespace launcher::facewin {
namespace {
struct State {
    HWND h=nullptr;ID3D11Device* device=nullptr;ID3D11DeviceContext* context=nullptr;IDXGISwapChain* chain=nullptr;ID3D11RenderTargetView* target=nullptr;
    face::Fonts fonts;std::string folder;unsigned wide=0;Calls calls;float leastW=900,leastH=640;int dpi=96;bool drawing=false,still=false,lost=false;double clock=0;ULONGLONG last=0,drawn=0;std::deque<face::Act> done;
} s;
constexpr UINT Do=WM_APP+31;
template<class T> void drop(T*& p){if(p){p->Release();p=nullptr;}}
template<class F> F user(const char* name){return reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"),name)));}
// OPENSTRAND_UI_DPI: another size than the monitor's, to look at it (as the plain controls have it, main.cpp).
int forcedDpi(){static const int d=[]{wchar_t v[16]={};if(!GetEnvironmentVariableW(L"OPENSTRAND_UI_DPI",v,16))return 0;const int n=_wtoi(v);return n>=48&&n<=960?n:0;}();return d;}
int dpiOf(HWND h){if(const int d=forcedDpi())return d;static const auto f=user<UINT(WINAPI*)(HWND)>("GetDpiForWindow");if(f&&h)if(const UINT d=f(h))return int(d);HDC dc=GetDC(nullptr);const int d=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(nullptr,dc);return d>0?d:96;}
float scale(){return float(s.dpi)/96.f;}
bool targetMade(){ID3D11Texture2D* back=nullptr;if(FAILED(s.chain->GetBuffer(0,__uuidof(ID3D11Texture2D),reinterpret_cast<void**>(&back)))||!back)return false;const bool ok=SUCCEEDED(s.device->CreateRenderTargetView(back,nullptr,&s.target));back->Release();return ok;}
bool deviceMade(){
    DXGI_SWAP_CHAIN_DESC d{};d.BufferCount=2;d.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;d.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;d.OutputWindow=s.h;d.SampleDesc.Count=1;d.Windowed=TRUE;d.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;
    const D3D_FEATURE_LEVEL want[]={D3D_FEATURE_LEVEL_11_0,D3D_FEATURE_LEVEL_10_1,D3D_FEATURE_LEVEL_10_0};D3D_FEATURE_LEVEL got;
    for(auto kind:{D3D_DRIVER_TYPE_HARDWARE,D3D_DRIVER_TYPE_WARP})for(auto swap:{DXGI_SWAP_EFFECT_FLIP_DISCARD,DXGI_SWAP_EFFECT_DISCARD}){
        d.SwapEffect=swap;if(SUCCEEDED(D3D11CreateDeviceAndSwapChain(nullptr,kind,nullptr,0,want,3,D3D11_SDK_VERSION,&d,&s.chain,&s.device,&got,&s.context)))return targetMade();}
    return false;}
void sized(){RECT r;GetClientRect(s.h,&r);if(r.right>0&&r.bottom>0&&s.calls.sized)s.calls.sized(float(r.right)/scale(),float(r.bottom)/scale());}
void look(HWND h){   // a dark title bar in the face's own colour, where Windows can
    using Set=HRESULT(WINAPI*)(HWND,DWORD,const void*,DWORD);static const auto set=reinterpret_cast<Set>(reinterpret_cast<void*>(GetProcAddress(LoadLibraryExW(L"dwmapi.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32),"DwmSetWindowAttribute")));if(!set)return;
    const BOOL dark=TRUE;if(FAILED(set(h,20,&dark,sizeof dark)))set(h,19,&dark,sizeof dark);const COLORREF bar=RGB(0x0B,0x13,0x1A),text=RGB(0xA9,0xBA,0xC6);set(h,35,&bar,sizeof bar);set(h,36,&text,sizeof text);}
LRESULT CALLBACK procedure(HWND h,UINT m,WPARAM w,LPARAM l){
    if(s.h&&ImGui::GetCurrentContext()&&ImGui_ImplWin32_WndProcHandler(h,m,w,l))return 1;
    switch(m){
    case WM_SIZE:if(s.chain&&w!=SIZE_MINIMIZED){drop(s.target);s.chain->ResizeBuffers(0,0,0,DXGI_FORMAT_UNKNOWN,0);if(!targetMade())s.lost=true;sized();if(!s.drawing)draw();}return 0;
    case WM_GETMINMAXINFO:{RECT r{0,0,LONG(s.leastW*scale()),LONG(s.leastH*scale())};AdjustWindowRectEx(&r,WS_OVERLAPPEDWINDOW,FALSE,0);reinterpret_cast<MINMAXINFO*>(l)->ptMinTrackSize={r.right-r.left,r.bottom-r.top};return 0;}
    case WM_DPICHANGED:{s.dpi=LOWORD(w);face::style(scale());if(s.calls.scaled)s.calls.scaled(s.dpi);const RECT* r=reinterpret_cast<RECT*>(l);SetWindowPos(h,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);return 0;}
    case WM_TIMER:draw();return 0;
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:{PAINTSTRUCT p;BeginPaint(h,&p);EndPaint(h,&p);draw();return 0;}
    case WM_ACTIVATE:if(LOWORD(w)!=WA_INACTIVE&&s.calls.front)s.calls.front();break;
    case WM_CLOSE:if(s.calls.closing)s.calls.closing();return 0;
    case WM_SYSCOMMAND:if((w&0xfff0)==SC_KEYMENU)return 0;break;
    case Do:if(!s.done.empty()){const auto a=std::move(s.done.front());s.done.pop_front();if(s.calls.act)s.calls.act(a);}return 0;
    default:break;}
    return DefWindowProcW(h,m,w,l);
}
}
bool on(){return s.h!=nullptr;}
HWND window(){return s.h;}
void still(bool v){s.still=v;}
void draw(){
    if(!s.h||s.drawing||!s.target||IsIconic(s.h))return;
    const auto now=GetTickCount64();const bool front=GetForegroundWindow()==s.h;
    if(now<s.drawn+(s.still?250:front?0:90))return;   // behind another window, or beside a running game: few pictures
    s.drawing=true;s.drawn=now;if(s.last&&!s.still)s.clock+=std::min(.1,double(now-s.last)/1000);s.last=now;
    face::Scene scene;if(!s.calls.picture){scene=s.calls.scene();face::speak(scene);}
    if(const unsigned want=face::scripts();want&~s.wide)face::widen(s.fonts,s.folder,want,s.wide,common::tongue::code());
    ImGui_ImplDX11_NewFrame();ImGui_ImplWin32_NewFrame();ImGui::NewFrame();const auto& io=ImGui::GetIO();
    auto acts=s.calls.picture?s.calls.picture(s.fonts,io.DisplaySize.x,io.DisplaySize.y,scale(),20+s.clock):face::draw(scene,s.fonts,io.DisplaySize.x,io.DisplaySize.y,scale(),20+s.clock);
    ImGui::Render();const float clear[4]={.027f,.043f,.063f,1};s.context->OMSetRenderTargets(1,&s.target,nullptr);s.context->ClearRenderTargetView(s.target,clear);ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    const HRESULT r=s.chain->Present(front?1:0,0);s.drawing=false;
    if(r==DXGI_ERROR_DEVICE_REMOVED||r==DXGI_ERROR_DEVICE_RESET||s.lost){   // the driver was updated or fell over: everything again
        s.lost=false;ImGui_ImplDX11_Shutdown();drop(s.target);drop(s.chain);drop(s.context);drop(s.device);if(deviceMade())ImGui_ImplDX11_Init(s.device,s.context);}
    for(auto& a:acts){s.done.push_back(std::move(a));PostMessageW(s.h,Do,0,0);}
}
bool open(HINSTANCE instance,const wchar_t* title,int icon,float w,float h,float leastW,float leastH,int show,Calls calls,std::string& why){
    s=State();s.calls=std::move(calls);s.leastW=leastW;s.leastH=leastH;
    WNDCLASSW c{};c.hInstance=instance;c.lpszClassName=L"OpenStrandFace";c.lpfnWndProc=procedure;c.hCursor=LoadCursorW(nullptr,IDC_ARROW);c.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(icon));RegisterClassW(&c);
    const HWND made=CreateWindowExW(0,c.lpszClassName,title,WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,800,600,nullptr,nullptr,instance,nullptr);
    if(!made){why="no window";return false;}
    s.dpi=dpiOf(made);look(made);
    {RECT r{0,0,LONG(w*scale()),LONG(h*scale())},work;AdjustWindowRectEx(&r,WS_OVERLAPPEDWINDOW,FALSE,0);SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);const int W=int(std::min(r.right-r.left,work.right-work.left)),H=int(std::min(r.bottom-r.top,work.bottom-work.top));
     SetWindowPos(made,nullptr,work.left+(work.right-work.left-W)/2,work.top+(work.bottom-work.top-H)/2,W,H,SWP_NOZORDER|SWP_NOACTIVATE);}
    s.h=made;if(!deviceMade()){why="Direct3D 11 did not start";close();return false;}
    ImGui::CreateContext();auto& io=ImGui::GetIO();io.IniFilename=nullptr;io.LogFilename=nullptr;io.ConfigFlags|=ImGuiConfigFlags_NavEnableKeyboard|ImGuiConfigFlags_NavEnableGamepad;io.ConfigNavCursorVisibleAuto=true;
    wchar_t folder[MAX_PATH]=L"C:\\Windows";GetWindowsDirectoryW(folder,MAX_PATH);char path[MAX_PATH*3]={};WideCharToMultiByte(CP_UTF8,0,folder,-1,path,sizeof path-1,nullptr,nullptr);s.folder=std::string(path)+"\\Fonts\\";s.wide=0;s.fonts=face::fonts(s.folder);
    face::style(scale());if(!ImGui_ImplWin32_Init(made)||!ImGui_ImplDX11_Init(s.device,s.context)){why="the drawing library did not start";close();return false;}
    if(s.calls.scaled)s.calls.scaled(s.dpi);
    sized();SetTimer(made,1,USER_TIMER_MINIMUM,nullptr);ShowWindow(made,show);SetForegroundWindow(made);draw();return true;
}
void close(){
    if(!s.h)return;const HWND h=s.h;KillTimer(h,1);
    if(ImGui::GetCurrentContext()){if(ImGui::GetIO().BackendRendererUserData)ImGui_ImplDX11_Shutdown();if(ImGui::GetIO().BackendPlatformUserData)ImGui_ImplWin32_Shutdown();ImGui::DestroyContext();}
    drop(s.target);drop(s.chain);drop(s.context);drop(s.device);s.h=nullptr;s.calls=Calls();DestroyWindow(h);
}
}
