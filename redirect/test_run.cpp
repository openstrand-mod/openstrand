// Quiet, explained test copies: see test_run.h. Windows only.
#include "test_run.h"
#include <initguid.h>   // this file defines the audio GUIDs it uses; no import library carries them
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <atomic>

namespace redirect::test_run {
namespace {
Sink sink=nullptr;
using ExitProcessFn=VOID(WINAPI*)(UINT);
using TerminateProcessFn=BOOL(WINAPI*)(HANDLE,UINT);
std::atomic<ExitProcessFn> real_exit{nullptr};
std::atomic<TerminateProcessFn> real_terminate{nullptr};
std::atomic<bool> traced{false};
std::atomic<uint64_t> silenced{0};
using ReleaseBufferFn=HRESULT(STDMETHODCALLTYPE*)(IAudioRenderClient*,UINT32,DWORD);
std::atomic<ReleaseBufferFn> real_release{nullptr};

void say(const wchar_t* kind,const wchar_t* from,const wchar_t* detail) noexcept {if(sink)sink(kind,from,detail);}

// Records the stack of the first exit. One thread only (the exchange), so the static buffers need no lock.
void trace(const char* how,UINT code) noexcept {
    if(traced.exchange(true)) return;
#ifdef MUTANT_TESTRUN_NO_TRACE
    return;
#endif
    static crash::ModuleTable modules;
    static crash::Text<8192> text;
    uint64_t frames[kMaxFrames]{};void* raw[kMaxFrames]{};
    const USHORT n=CaptureStackBackTrace(1,kMaxFrames,raw,nullptr);
    modules.clear();
    for(USHORT i=0;i<n;++i) {
        frames[i]=reinterpret_cast<uint64_t>(raw[i]);
        HMODULE m=nullptr;
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               static_cast<LPCWSTR>(raw[i]),&m) || !m) continue;
        const uint64_t base=reinterpret_cast<uint64_t>(m);
        if(modules.find(base)) continue;
        wchar_t path[MAX_PATH]{};
        if(!GetModuleFileNameW(m,path,MAX_PATH)) continue;
        const wchar_t* slash=std::wcsrchr(path,L'\\');const wchar_t* name=slash?slash+1:path;
        const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(m);
        const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS64*>(reinterpret_cast<const BYTE*>(m)+dos->e_lfanew);
        modules.add(base,nt->OptionalHeader.SizeOfImage,name,std::wcslen(name));
    }
    format_exit(text,how,code,GetCurrentThreadId(),modules,frames,n);
    say(L"EXIT_TRACE",L"process end",text.data());
}

HRESULT STDMETHODCALLTYPE hook_ReleaseBuffer(IAudioRenderClient* client,UINT32 frames,DWORD flags) {
    silenced.fetch_add(1,std::memory_order_relaxed);
    return real_release.load(std::memory_order_acquire)(client,frames,silent_flags(flags));
}

// The ReleaseBuffer every IAudioRenderClient of the system's audio client shares: a client of our own on the default
// endpoint has the same vtable as the one Wwise made.
void** find_vtable(wchar_t* why,size_t cap) noexcept {
    void** vtable=nullptr;
    IMMDeviceEnumerator* en=nullptr;IMMDevice* dev=nullptr;IAudioClient* client=nullptr;IAudioRenderClient* render=nullptr;WAVEFORMATEX* fmt=nullptr;
    const wchar_t* step=L"MMDeviceEnumerator";
    HRESULT hr=CoCreateInstance(CLSID_MMDeviceEnumerator,nullptr,CLSCTX_ALL,IID_IMMDeviceEnumerator,reinterpret_cast<void**>(&en));
    if(SUCCEEDED(hr)){step=L"GetDefaultAudioEndpoint";hr=en->GetDefaultAudioEndpoint(eRender,eConsole,&dev);}
    if(SUCCEEDED(hr)){step=L"Activate(IAudioClient)";hr=dev->Activate(IID_IAudioClient,CLSCTX_ALL,nullptr,reinterpret_cast<void**>(&client));}
    if(SUCCEEDED(hr)){step=L"GetMixFormat";hr=client->GetMixFormat(&fmt);}
    if(SUCCEEDED(hr)){step=L"Initialize";hr=client->Initialize(AUDCLNT_SHAREMODE_SHARED,0,10000000,0,fmt,nullptr);}
    if(SUCCEEDED(hr)){step=L"GetService(IAudioRenderClient)";hr=client->GetService(IID_IAudioRenderClient,reinterpret_cast<void**>(&render));}
    if(SUCCEEDED(hr) && render) vtable=*reinterpret_cast<void***>(render);
    else swprintf(why,cap,L"%ls failed (hr=0x%08lx)",step,static_cast<unsigned long>(hr));
    if(render)render->Release();
    if(fmt)CoTaskMemFree(fmt);
    if(client)client->Release();
    if(dev)dev->Release();
    if(en)en->Release();
    return vtable;
}

DWORD WINAPI mute_thread(LPVOID) {
    wchar_t why[160]=L"no audio device";
    void** vtable=nullptr;
    if(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) {vtable=find_vtable(why,160);CoUninitialize();}
    if(!vtable) {say(L"AUDIO_MUTE",L"not muted",why);return 0;}
    // IUnknown (3 slots), GetBuffer, ReleaseBuffer. The vtable lives in the audio DLL's read-only data: the slot is
    // written once, after the original is stored, so a call that comes in between still reaches the original.
    void** slot=&vtable[4];
    real_release.store(reinterpret_cast<ReleaseBufferFn>(*slot),std::memory_order_release);
    DWORD old=0;
    if(!VirtualProtect(slot,sizeof(void*),PAGE_READWRITE,&old)) {say(L"AUDIO_MUTE",L"not muted",L"vtable not writable");return 0;}
#ifndef MUTANT_TESTRUN_NO_PATCH
    *slot=reinterpret_cast<void*>(&hook_ReleaseBuffer);
#endif
    DWORD ignored=0;VirtualProtect(slot,sizeof(void*),old,&ignored);
    say(L"AUDIO_MUTE",L"muted",L"IAudioRenderClient::ReleaseBuffer sets SILENT for this process");
    // Evidence that the game's own audio goes through the hook: the first buffer, or none in a minute.
    for(unsigned i=0;i<240;++i) {
        if(silenced.load(std::memory_order_relaxed)) {say(L"AUDIO_MUTE",L"first buffer silenced",L"the game's audio passes through the hook");return 0;}
        Sleep(250);
    }
    say(L"AUDIO_MUTE",L"no buffer in 60 s",L"the game has not played audio yet (not an error before the first scene)");
    return 0;
}
}

void set_sink(Sink s) noexcept {sink=s;}
void set_exit_originals(FARPROC e,FARPROC t) noexcept {
    real_exit.store(reinterpret_cast<ExitProcessFn>(reinterpret_cast<void*>(e)));real_terminate.store(reinterpret_cast<TerminateProcessFn>(reinterpret_cast<void*>(t)));
}
VOID WINAPI hook_ExitProcess(UINT code) {
    trace("ExitProcess",code);
    real_exit.load()(code);
}
BOOL WINAPI hook_TerminateProcess(HANDLE process,UINT code) {
    // Only the process ending itself: a pseudo handle, or a handle with our own id.
    if(process==GetCurrentProcess() || GetProcessId(process)==GetCurrentProcessId()) trace("TerminateProcess",code);
    return real_terminate.load()(process,code);
}
void start_audio_mute() noexcept {
    HANDLE t=CreateThread(nullptr,0,mute_thread,nullptr,0,nullptr);
    if(t) CloseHandle(t); else say(L"AUDIO_MUTE",L"not muted",L"no thread");
}
}
