// Windows fixture for the avrt.dll proxy: a stand-in for ds.exe that imports avrt.dll statically. Run from a folder
// that holds the proxy as avrt.dll; prints one JSON line. Never touches a game or a real save folder.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <initguid.h>
#include <avrt.h>
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <psapi.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
static std::string narrow(const std::wstring& s) {
    std::string q;
    for(auto c:s) {if(c==L'\\'||c==L'"') q+='\\'; q+=c>126||c<32?'?':(char)c;}
    return q;
}
static std::wstring env(const wchar_t* k) {wchar_t b[32768];auto n=GetEnvironmentVariableW(k,b,32768);return n&&n<32768?b:L"";}
// Names compared as Windows compares file names, in any script and case (_wcsicmp depends on the C runtime's locale).
static bool same_name(const std::wstring& a,const std::wstring& b) {return CompareStringOrdinal(a.c_str(),int(a.size()),b.c_str(),int(b.size()),TRUE)==CSTR_EQUAL;}
static std::wstring module_path(HMODULE m) {wchar_t b[32768];auto n=GetModuleFileNameW(m,b,32768);return n&&n<32768?std::wstring(b):L"";}
using Set=HANDLE(WINAPI*)(LPCWSTR,LPDWORD);
using Revert=BOOL(WINAPI*)(HANDLE);
using OrderEx=BOOL(WINAPI*)(PHANDLE,PLARGE_INTEGER,GUID*,PLARGE_INTEGER,LPCWSTR);
using Delete=BOOL(WINAPI*)(HANDLE);
// `audio`: play one buffer through WASAPI the way Wwise does (GetBuffer, ReleaseBuffer with no flags) so a muting proxy's
// hook sees a call. Prints one JSON line; "device":false when the machine has no render endpoint.
static int audio() {
    CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    IMMDeviceEnumerator* en=nullptr;IMMDevice* dev=nullptr;IAudioClient* client=nullptr;IAudioRenderClient* render=nullptr;WAVEFORMATEX* fmt=nullptr;
    HRESULT hr=CoCreateInstance(CLSID_MMDeviceEnumerator,nullptr,CLSCTX_ALL,IID_IMMDeviceEnumerator,reinterpret_cast<void**>(&en));
    if(SUCCEEDED(hr))hr=en->GetDefaultAudioEndpoint(eRender,eConsole,&dev);
    if(SUCCEEDED(hr))hr=dev->Activate(IID_IAudioClient,CLSCTX_ALL,nullptr,reinterpret_cast<void**>(&client));
    if(SUCCEEDED(hr))hr=client->GetMixFormat(&fmt);
    if(SUCCEEDED(hr))hr=client->Initialize(AUDCLNT_SHAREMODE_SHARED,0,10000000,0,fmt,nullptr);
    if(SUCCEEDED(hr))hr=client->GetService(IID_IAudioRenderClient,reinterpret_cast<void**>(&render));
    BYTE* data=nullptr;
    // The proxy's thread puts its hook in the vtable some tens of milliseconds after start-up: keep calling for 3 s.
    for(unsigned i=0;i<15 && SUCCEEDED(hr);++i) {
        hr=render->GetBuffer(480,&data);
        if(SUCCEEDED(hr))hr=render->ReleaseBuffer(480,0);
        if(i==0){std::printf("{\"device\":%s,\"hr\":%ld}\n",SUCCEEDED(hr)?"true":"false",static_cast<long>(hr));std::fflush(stdout);}
        Sleep(200);
    }
    if(FAILED(hr)){std::printf("{\"device\":false,\"hr\":%ld}\n",static_cast<long>(hr));std::fflush(stdout);}
    return 0;
}
int main(int argc,char** argv) {
    if(argc>1 && !std::strcmp(argv[1],"audio")) return audio();
    // `exit-terminate` and `exit-process`: end the process the two ways the exit tracer covers, after the JSON line.
    const char* ending=argc>1?argv[1]:"";
    std::wstring system=env(L"SystemRoot")+L"\\System32\\avrt.dll";
    // 1. Which avrt.dll did the loader bind to ds.exe-style static imports? The proxy beside the exe.
    HMODULE bound=GetModuleHandleW(L"avrt.dll");
    std::wstring bound_path=module_path(bound);
    wchar_t exe[32768];GetModuleFileNameW(nullptr,exe,32768);
    std::wstring folder(exe);folder.resize(folder.find_last_of(L'\\')+1);
    bool proxy_first=!bound_path.empty() && same_name(bound_path,folder+L"avrt.dll");
    // 2. Reference: the real DLL by full path, called directly.
    HMODULE real=LoadLibraryExW(system.c_str(),nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
    auto rset=real?reinterpret_cast<Set>(GetProcAddress(real,"AvSetMmThreadCharacteristicsW")):nullptr;
    auto rrev=real?reinterpret_cast<Revert>(GetProcAddress(real,"AvRevertMmThreadCharacteristics")):nullptr;
    auto rord=real?reinterpret_cast<OrderEx>(GetProcAddress(real,"AvRtCreateThreadOrderingGroupExW")):nullptr;
    bool real_distinct=real && real!=bound && same_name(module_path(real),system);
    // 3. The same calls through the proxy (static imports) must behave exactly like the real DLL.
    // One MMCSS registration per thread: call through the proxy and revert, then repeat on the real DLL.
    DWORD idx=0,ridx=0;
    SetLastError(0);HANDLE h=AvSetMmThreadCharacteristicsW(L"Audio",&idx);DWORD e1=GetLastError();
    BOOL back=h?AvRevertMmThreadCharacteristics(h):FALSE;
    SetLastError(0);HANDLE rh=rset?rset(L"Audio",&ridx):nullptr;DWORD re1=GetLastError();
    BOOL rback=rh&&rrev?rrev(rh):FALSE;
    // bad task name: a deterministic error code
    DWORD bad=0;SetLastError(0);HANDLE hb=AvSetMmThreadCharacteristicsW(L"No Such Task Name",&bad);DWORD e2=GetLastError();
    SetLastError(0);HANDLE rb=rset?rset(L"No Such Task Name",&bad):nullptr;DWORD re2=GetLastError();
    // five arguments: the fifth goes on the stack and must survive the stub
    HANDLE g=nullptr,rg=nullptr;LARGE_INTEGER period{},timeout{};period.QuadPart=-100000;timeout.QuadPart=-100000;
    SetLastError(0);BOOL ok5=AvRtCreateThreadOrderingGroupExW(&g,&period,nullptr,&timeout,L"No Such Task Name");DWORD e5=GetLastError();
    SetLastError(0);BOOL rok5=rord?rord(&rg,&period,nullptr,&timeout,L"No Such Task Name"):FALSE;DWORD re5=GetLastError();
    bool forwarded=real_distinct && rset && ((h!=nullptr)==(rh!=nullptr)) && e1==re1 && back==rback &&
                   ((hb!=nullptr)==(rb!=nullptr)) && e2==re2 && ok5==rok5 && e5==re5 && (rh==nullptr||(h!=nullptr && idx!=0));
    // 4. Redirect initialised: known-folder environment points into the instance, and a file created under the
    // "real" folder lands in the instance instead.
    std::wstring local=env(L"LOCALAPPDATA"),instance=env(L"COOP_REDIRECT_INSTANCE"),real_local=env(L"COOP_REAL_LOCAL");
    bool env_redirected=!instance.empty() && same_name(local,instance+L"\\local");
    DWORD marker=1;
    if(!real_local.empty()) {
        HANDLE f=CreateFileW((real_local+L"\\proxy-fixture-marker.txt").c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        marker=f==INVALID_HANDLE_VALUE?GetLastError():0;
        if(f!=INVALID_HANDLE_VALUE) {DWORD n=0;WriteFile(f,"x",1,&n,nullptr);CloseHandle(f);}
    }
    std::printf("{\"proxy_first\":%s,\"bound\":\"%s\",\"real_distinct\":%s,\"forwarded\":%s,\"set_handle\":%s,\"real_set_handle\":%s,"
                "\"err\":[%lu,%lu,%lu,%lu,%lu,%lu],\"env_redirected\":%s,\"marker_error\":%lu}\n",
                proxy_first?"true":"false",narrow(bound_path).c_str(),real_distinct?"true":"false",forwarded?"true":"false",
                h?"true":"false",rh?"true":"false",e1,re1,e2,re2,e5,re5,env_redirected?"true":"false",marker);
    std::fflush(stdout);
    if(!std::strcmp(ending,"exit-terminate")) TerminateProcess(GetCurrentProcess(),7);
    if(!std::strcmp(ending,"exit-process")) ExitProcess(9);
    return 0;
}
