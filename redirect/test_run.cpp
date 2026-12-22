// Quiet, explained test copies: see test_run.h. Windows only.
#include "test_run.h"
#include <initguid.h>   // this file defines the audio GUIDs it uses; no import library carries them
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <atomic>
#include <string>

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

// COOP_AUDIO_RECORD=1: what the muted game would have played, as a mono WAV next to the audit log, so that a test can hear it. One audio
// thread writes it; the header's sizes are left at their largest (a reader takes what is there).
using GetBufferFn=HRESULT(STDMETHODCALLTYPE*)(IAudioRenderClient*,UINT32,BYTE**);
std::atomic<GetBufferFn> real_get{nullptr};
std::atomic<BYTE*> filling{nullptr};
HANDLE recording=INVALID_HANDLE_VALUE;WORD record_channels=0;DWORD record_rate=0;
HRESULT STDMETHODCALLTYPE hook_GetBuffer(IAudioRenderClient* client,UINT32 frames,BYTE** data) {
    const HRESULT hr=real_get.load(std::memory_order_acquire)(client,frames,data);
    filling.store(SUCCEEDED(hr)&&data?*data:nullptr,std::memory_order_release);
    return hr;
}
void record(UINT32 frames,DWORD flags) noexcept {
    const auto* from=reinterpret_cast<const float*>(filling.exchange(nullptr,std::memory_order_acq_rel));
    if(recording==INVALID_HANDLE_VALUE || !record_channels) return;
    static int16_t out[4800];
    for(UINT32 done=0;done<frames;) {
        const UINT32 n=frames-done<4800?frames-done:4800;
        for(UINT32 i=0;i<n;++i) {
            float v=0;if(from && !(flags&kBufferFlagsSilent)) for(WORD c=0;c<record_channels;++c) v+=from[size_t(done+i)*record_channels+c];
            v=v>1?1:v<-1?-1:v;out[i]=static_cast<int16_t>(v*32767);
        }
        DWORD wrote=0;WriteFile(recording,out,n*2,&wrote,nullptr);done+=n;
    }
}
void open_record(const WAVEFORMATEX* fmt) noexcept {
    wchar_t on[8]{};if(!GetEnvironmentVariableW(L"COOP_AUDIO_RECORD",on,8) || on[0]!=L'1') return;
    const bool real=fmt->wBitsPerSample==32;if(!real) {say(L"AUDIO_RECORD",L"off",L"the mix format is not 32 bit float");return;}
    std::wstring path=crash::log_path();const auto slash=path.find_last_of(L"\\/");if(slash==std::wstring::npos) return;
    path=path.substr(0,slash+1)+L"audio.wav";
    HANDLE f=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE) {say(L"AUDIO_RECORD",L"off",L"the file could not be made");return;}
    struct {char riff[4];uint32_t size;char wave[8];uint32_t len;uint16_t pcm,channels;uint32_t rate,bytes;uint16_t block,bits;char data[4];uint32_t bytesOfData;} h=
        {{'R','I','F','F'},0x7fffffff,{'W','A','V','E','f','m','t',' '},16,1,1,fmt->nSamplesPerSec,fmt->nSamplesPerSec*2,2,16,{'d','a','t','a'},0x7fffff00};
    DWORD wrote=0;WriteFile(f,&h,sizeof h,&wrote,nullptr);
    record_channels=fmt->nChannels;record_rate=fmt->nSamplesPerSec;recording=f;
    say(L"AUDIO_RECORD",L"on",path.c_str());
}

HRESULT STDMETHODCALLTYPE hook_ReleaseBuffer(IAudioRenderClient* client,UINT32 frames,DWORD flags) {
    record(frames,flags);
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
    if(SUCCEEDED(hr) && render) {vtable=*reinterpret_cast<void***>(render);open_record(fmt);}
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
    if(!VirtualProtect(&vtable[3],2*sizeof(void*),PAGE_READWRITE,&old)) {say(L"AUDIO_MUTE",L"not muted",L"vtable not writable");return 0;}
#ifndef MUTANT_TESTRUN_NO_PATCH
    if(recording!=INVALID_HANDLE_VALUE) {real_get.store(reinterpret_cast<GetBufferFn>(vtable[3]),std::memory_order_release);vtable[3]=reinterpret_cast<void*>(&hook_GetBuffer);}
    *slot=reinterpret_cast<void*>(&hook_ReleaseBuffer);
#endif
    DWORD ignored=0;VirtualProtect(&vtable[3],2*sizeof(void*),old,&ignored);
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
