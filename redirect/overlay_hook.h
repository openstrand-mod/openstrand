#pragma once
// The game's picture just before it is shown, for the mod's overlay (mod/overlay.h). The game looks CreateDXGIFactory2 up by
// name (a delayed import), so the lookup hands out a wrapper; the factory it makes tells which queue shows the picture
// when it makes the swap chain, and the swap chain's Present, Present1, ResizeBuffers and ResizeBuffers1 go through here.
// Other swap chains and everything before the mod is ready pass through untouched. Included by redirect.cpp.
#include <d3d12.h>
#include <dxgi1_4.h>
#include <atomic>
namespace overlay_hook {
using Frame=void(*)(void* chain,void* queue,int kind);
inline std::atomic<Frame> frame{nullptr};                      // mod_overlay_present, once the mod runs
inline std::atomic<void*> chain{nullptr},queue{nullptr};
inline void (*say)(const wchar_t* what)=nullptr;
using Factory=HRESULT(WINAPI*)(UINT,REFIID,void**);using Factory1=HRESULT(WINAPI*)(REFIID,void**);
inline Factory realFactory2=nullptr;inline Factory1 realFactory1=nullptr;
using ForHwnd=HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory2*,IUnknown*,HWND,const DXGI_SWAP_CHAIN_DESC1*,const DXGI_SWAP_CHAIN_FULLSCREEN_DESC*,IDXGIOutput*,IDXGISwapChain1**);
using Present=HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*,UINT,UINT);
using Present1=HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain1*,UINT,UINT,const DXGI_PRESENT_PARAMETERS*);
using Resize=HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*,UINT,UINT,UINT,DXGI_FORMAT,UINT);
using Resize1=HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain3*,UINT,UINT,UINT,DXGI_FORMAT,UINT,const UINT*,IUnknown* const*);
inline ForHwnd realForHwnd=nullptr;inline Present realPresent=nullptr;inline Present1 realPresent1=nullptr;inline Resize realResize=nullptr;inline Resize1 realResize1=nullptr;
template<class F> bool slot(void* object,size_t index,F hook,F& real){
    void** v=*reinterpret_cast<void***>(object)+index;if(*v==reinterpret_cast<void*>(hook))return true;
    DWORD old=0;if(!VirtualProtect(v,sizeof *v,PAGE_READWRITE,&old))return false;
    real=reinterpret_cast<F>(*v);InterlockedExchangePointer(v,reinterpret_cast<void*>(hook));VirtualProtect(v,sizeof *v,old,&old);return true;}
inline void call(void* c,int kind){if(c==chain.load())if(auto f=frame.load(std::memory_order_acquire))f(c,queue.load(),kind);}
inline HRESULT STDMETHODCALLTYPE onPresent(IDXGISwapChain* c,UINT a,UINT f){if(!(f&DXGI_PRESENT_TEST))call(c,0);return realPresent(c,a,f);}
inline HRESULT STDMETHODCALLTYPE onPresent1(IDXGISwapChain1* c,UINT a,UINT f,const DXGI_PRESENT_PARAMETERS* p){if(!(f&DXGI_PRESENT_TEST))call(static_cast<IDXGISwapChain*>(c),0);return realPresent1(c,a,f,p);}
inline HRESULT STDMETHODCALLTYPE onResize(IDXGISwapChain* c,UINT n,UINT w,UINT h,DXGI_FORMAT f,UINT g){call(c,1);return realResize(c,n,w,h,f,g);}
inline HRESULT STDMETHODCALLTYPE onResize1(IDXGISwapChain3* c,UINT n,UINT w,UINT h,DXGI_FORMAT f,UINT g,const UINT* m,IUnknown* const* q){call(static_cast<IDXGISwapChain*>(c),1);return realResize1(c,n,w,h,f,g,m,q);}
inline HRESULT STDMETHODCALLTYPE onForHwnd(IDXGIFactory2* self,IUnknown* device,HWND w,const DXGI_SWAP_CHAIN_DESC1* d,const DXGI_SWAP_CHAIN_FULLSCREEN_DESC* fs,IDXGIOutput* o,IDXGISwapChain1** out){
    const HRESULT r=realForHwnd(self,device,w,d,fs,o,out);
    ID3D12CommandQueue* q=nullptr;
    if(SUCCEEDED(r)&&out&&*out&&device&&SUCCEEDED(device->QueryInterface(__uuidof(ID3D12CommandQueue),reinterpret_cast<void**>(&q)))&&q){
        q->Release();queue=q;chain=static_cast<IDXGISwapChain*>(*out);
        bool ok=slot(*out,8,&onPresent,realPresent)&&slot(*out,22,&onPresent1,realPresent1)&&slot(*out,13,&onResize,realResize);
        IDXGISwapChain3* three=nullptr;if(ok&&SUCCEEDED((*out)->QueryInterface(__uuidof(IDXGISwapChain3),reinterpret_cast<void**>(&three)))&&three){ok=slot(three,39,&onResize1,realResize1);three->Release();}
        if(say)say(ok?L"the game's picture found":L"the swap chain could not be followed");}
    return r;}
inline void follow(void* factory){
    IDXGIFactory2* f=nullptr;if(factory&&SUCCEEDED(static_cast<IUnknown*>(factory)->QueryInterface(__uuidof(IDXGIFactory2),reinterpret_cast<void**>(&f)))&&f){slot(f,15,&onForHwnd,realForHwnd);f->Release();}}
inline HRESULT WINAPI onFactory2(UINT flags,REFIID id,void** out){const HRESULT r=realFactory2(flags,id,out);if(SUCCEEDED(r)&&out)follow(*out);return r;}
inline HRESULT WINAPI onFactory1(REFIID id,void** out){const HRESULT r=realFactory1(id,out);if(SUCCEEDED(r)&&out)follow(*out);return r;}
// The address to hand out for a name the game looks up; nullptr: not ours.
inline FARPROC lookup(const char* name,FARPROC real){
    if(!std::strcmp(name,"CreateDXGIFactory2")){realFactory2=reinterpret_cast<Factory>(reinterpret_cast<void*>(real));return reinterpret_cast<FARPROC>(reinterpret_cast<void*>(&onFactory2));}
    if(!std::strcmp(name,"CreateDXGIFactory1")){realFactory1=reinterpret_cast<Factory1>(reinterpret_cast<void*>(real));return reinterpret_cast<FARPROC>(reinterpret_cast<void*>(&onFactory1));}
    return nullptr;}
}
