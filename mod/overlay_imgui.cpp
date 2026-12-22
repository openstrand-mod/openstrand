// Dear ImGui and its DirectX 12 renderer as one unit (vendor/imgui/README.md). The shader compiler is the one the game has
// already loaded, looked up by name: no import of mod.dll's own may load a DirectX library before the game does.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3dcompiler.h>
#include <dxgi1_5.h>
namespace {
HRESULT WINAPI loadedD3DCompile(LPCVOID src,SIZE_T n,LPCSTR name,const D3D_SHADER_MACRO* defines,ID3DInclude* include,LPCSTR entry,LPCSTR target,UINT f1,UINT f2,ID3DBlob** code,ID3DBlob** errors){
    const HMODULE m=GetModuleHandleW(L"d3dcompiler_47.dll");
    const auto fn=m?reinterpret_cast<decltype(&loadedD3DCompile)>(reinterpret_cast<void*>(GetProcAddress(m,"D3DCompile"))):nullptr;
    return fn?fn(src,n,name,defines,include,entry,target,f1,f2,code,errors):E_FAIL;
}
HRESULT WINAPI loadedFactory1(REFIID id,void** out){
    const HMODULE m=GetModuleHandleW(L"dxgi.dll");
    const auto fn=m?reinterpret_cast<decltype(&loadedFactory1)>(reinterpret_cast<void*>(GetProcAddress(m,"CreateDXGIFactory1"))):nullptr;
    return fn?fn(id,out):E_FAIL;
}
}
#define D3DCompile loadedD3DCompile
#define CreateDXGIFactory1 loadedFactory1
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wpedantic"
#define IMGUI_DISABLE_DEMO_WINDOWS
#define IMGUI_DISABLE_WIN32_DEFAULT_CLIPBOARD_FUNCTIONS
#define IMGUI_DISABLE_WIN32_DEFAULT_IME_FUNCTIONS
#include "../vendor/imgui/imgui.cpp"
#include "../vendor/imgui/imgui_draw.cpp"
#include "../vendor/imgui/imgui_tables.cpp"
#include "../vendor/imgui/imgui_widgets.cpp"
#include "../vendor/imgui/imgui_impl_dx12.cpp"
#pragma GCC diagnostic pop
#endif
