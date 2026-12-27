#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include "voice_wasapi_win.h"
#include <ws2tcpip.h>
#include "../common/random.h"
#include <initguid.h>
#include <objbase.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <propsys.h>
#include <algorithm>
#include <cstring>

namespace ds::voice {
namespace {

// Local GUID/PROPERTYKEY definitions avoid MinGW uuid/initguid linkage drift.
const GUID kSubTypePcm = {0x00000001, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
const GUID kSubTypeFloat = {0x00000003, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
const PROPERTYKEY kFriendlyName = {{0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}}, 14};

template <typename T>
struct ComPtr {
    T* p = nullptr;
    ComPtr() = default;
    ~ComPtr() { reset(); }
    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;
    void reset(T* next = nullptr) { if (p) p->Release(); p = next; }
    T** put() { reset(); return &p; }
    T* operator->() const { return p; }
    explicit operator bool() const { return p != nullptr; }
};

struct CoTaskMemGuard {
    void* p = nullptr;
    ~CoTaskMemGuard() { if (p) CoTaskMemFree(p); }
};

struct LockGuard {
    CRITICAL_SECTION& cs;
    explicit LockGuard(CRITICAL_SECTION& c) : cs(c) { EnterCriticalSection(&cs); }
    ~LockGuard() { LeaveCriticalSection(&cs); }
};

std::wstring toWide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

std::string toUtf8(const wchar_t* s) {
    if (!s || !*s) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string out(size_t(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s, -1, out.data(), n - 1, nullptr, nullptr);
    return out;
}

// The session nonce is a secret of the voice handshake: the system's generator or no session (never a clock).
bool randomNonce(uint64_t& v) {
    try { v = common::random64(); return true; } catch (const std::exception&) { return false; }
}

bool parseMixFormat(const WAVEFORMATEX* wf, AudioFormat& out) {
    if (!wf || wf->nChannels < 1 || wf->nChannels > 8) return false;
    out.sampleRate = wf->nSamplesPerSec;
    out.channels = wf->nChannels;
    if (wf->wFormatTag == WAVE_FORMAT_IEEE_FLOAT && wf->wBitsPerSample == 32) {
        out.format = SampleFormat::Float32;
        return out.valid();
    }
    if (wf->wFormatTag == WAVE_FORMAT_PCM && (wf->wBitsPerSample == 16 || wf->wBitsPerSample == 32)) {
        out.format = wf->wBitsPerSample == 16 ? SampleFormat::Int16 : SampleFormat::Int32;
        return out.valid();
    }
    if (wf->wFormatTag == WAVE_FORMAT_EXTENSIBLE && wf->cbSize >= 22) {
        const auto* ext = reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(wf);
        if (IsEqualGUID(ext->SubFormat, kSubTypeFloat) && wf->wBitsPerSample == 32) {
            out.format = SampleFormat::Float32;
            return out.valid();
        }
        if (IsEqualGUID(ext->SubFormat, kSubTypePcm) && (wf->wBitsPerSample == 16 || wf->wBitsPerSample == 32)) {
            out.format = wf->wBitsPerSample == 16 ? SampleFormat::Int16 : SampleFormat::Int32;
            return out.valid();
        }
    }
    return false;
}

bool openEndpoint(IMMDeviceEnumerator* enumerator, EDataFlow flow, const std::string& id, ComPtr<IMMDevice>& device) {
    if (!id.empty()) {
        auto wideId = toWide(id);
        if (!wideId.empty() && SUCCEEDED(enumerator->GetDevice(wideId.c_str(), device.put()))) return true;
    }
    if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(flow, eCommunications, device.put()))) return true;
    return SUCCEEDED(enumerator->GetDefaultAudioEndpoint(flow, eConsole, device.put()));
}

struct CaptureStream {
    ComPtr<IAudioClient> client;
    ComPtr<IAudioCaptureClient> capture;
    HANDLE event = nullptr;
    CaptureResampler resampler;
    bool open = false;

    ~CaptureStream() { close(); }
    void close() {
        if (client) client->Stop();
        capture.reset();
        client.reset();
        if (event) { CloseHandle(event); event = nullptr; }
        resampler.reset();
        open = false;
    }
    bool init(IMMDeviceEnumerator* enumerator, const std::string& deviceId) {
        close();
        ComPtr<IMMDevice> dev;
        if (!openEndpoint(enumerator, eCapture, deviceId, dev)) return false;
        if (FAILED(dev->Activate(IID_IAudioClient, CLSCTX_ALL, nullptr, reinterpret_cast<void**>(client.put())))) return false;
        WAVEFORMATEX* rawFmt = nullptr;
        if (FAILED(client->GetMixFormat(&rawFmt)) || !rawFmt) { close(); return false; }
        CoTaskMemGuard fmtGuard{rawFmt};
        AudioFormat af;
        if (!parseMixFormat(rawFmt, af) || !resampler.configure(af)) { close(); return false; }
        event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!event) { close(); return false; }
        const REFERENCE_TIME bufferDuration = 400000; // 40 ms
        if (FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK, bufferDuration, 0, rawFmt, nullptr))) {
            close(); return false;
        }
        if (FAILED(client->SetEventHandle(event))) { close(); return false; }
        if (FAILED(client->GetService(IID_IAudioCaptureClient, reinterpret_cast<void**>(capture.put())))) { close(); return false; }
        if (FAILED(client->Start())) { close(); return false; }
        open = true;
        return true;
    }
};

struct RenderStream {
    ComPtr<IAudioClient> client;
    ComPtr<IAudioRenderClient> render;
    HANDLE event = nullptr;
    UINT32 bufferFrames = 0;
    RenderResampler resampler;
    bool open = false;

    ~RenderStream() { close(); }
    void close() {
        if (client) client->Stop();
        render.reset();
        client.reset();
        if (event) { CloseHandle(event); event = nullptr; }
        bufferFrames = 0;
        resampler.reset();
        open = false;
    }
    bool init(IMMDeviceEnumerator* enumerator, const std::string& deviceId) {
        close();
        ComPtr<IMMDevice> dev;
        if (!openEndpoint(enumerator, eRender, deviceId, dev)) return false;
        if (FAILED(dev->Activate(IID_IAudioClient, CLSCTX_ALL, nullptr, reinterpret_cast<void**>(client.put())))) return false;
        WAVEFORMATEX* rawFmt = nullptr;
        if (FAILED(client->GetMixFormat(&rawFmt)) || !rawFmt) { close(); return false; }
        CoTaskMemGuard fmtGuard{rawFmt};
        AudioFormat af;
        if (!parseMixFormat(rawFmt, af) || !resampler.configure(af)) { close(); return false; }
        event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!event) { close(); return false; }
        const REFERENCE_TIME bufferDuration = 400000; // 40 ms
        if (FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK, bufferDuration, 0, rawFmt, nullptr))) {
            close(); return false;
        }
        if (FAILED(client->GetBufferSize(&bufferFrames)) || bufferFrames == 0) { close(); return false; }
        if (FAILED(client->SetEventHandle(event))) { close(); return false; }
        if (FAILED(client->GetService(IID_IAudioRenderClient, reinterpret_cast<void**>(render.put())))) { close(); return false; }
        // Prime buffer with silence so Start() begins cleanly.
        BYTE* prime = nullptr;
        if (SUCCEEDED(render->GetBuffer(bufferFrames, &prime)) && prime) {
            render->ReleaseBuffer(bufferFrames, AUDCLNT_BUFFERFLAGS_SILENT);
        }
        if (FAILED(client->Start())) { close(); return false; }
        open = true;
        return true;
    }
};

void sendPackets(SOCKET sock, const sockaddr_in& dest, std::vector<Buffer>& packets) {
    for (const auto& pkt : packets) {
        if (!pkt.empty()) {
            sendto(sock, reinterpret_cast<const char*>(pkt.data()), int(pkt.size()), 0,
                   reinterpret_cast<const sockaddr*>(&dest), sizeof(dest));
        }
    }
    packets.clear();
}

} // namespace

std::vector<AudioDevice> listAudioDevices(bool capture) {
    std::vector<AudioDevice> out;
    out.push_back({"", "System default"});
    HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool needUninit = (co == S_OK || co == S_FALSE);
    ComPtr<IMMDeviceEnumerator> enumerator;
    if (SUCCEEDED(CoCreateInstance(CLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL, IID_IMMDeviceEnumerator,
                                   reinterpret_cast<void**>(enumerator.put())))) {
        ComPtr<IMMDeviceCollection> collection;
        if (SUCCEEDED(enumerator->EnumAudioEndpoints(capture ? eCapture : eRender, DEVICE_STATE_ACTIVE, collection.put()))) {
            UINT count = 0;
            if (SUCCEEDED(collection->GetCount(&count))) {
                for (UINT i = 0; i < count && i < 64; ++i) {
                    ComPtr<IMMDevice> dev;
                    if (FAILED(collection->Item(i, dev.put()))) continue;
                    LPWSTR rawId = nullptr;
                    if (FAILED(dev->GetId(&rawId)) || !rawId) continue;
                    CoTaskMemGuard idGuard{rawId};
                    std::string id = toUtf8(rawId);
                    std::string name = id;
                    ComPtr<IPropertyStore> store;
                    if (SUCCEEDED(dev->OpenPropertyStore(STGM_READ, store.put()))) {
                        PROPVARIANT pv;
                        PropVariantInit(&pv);
                        if (SUCCEEDED(store->GetValue(kFriendlyName, &pv))) {
                            if (pv.vt == VT_LPWSTR && pv.pwszVal) name = toUtf8(pv.pwszVal);
                            PropVariantClear(&pv);
                        }
                    }
                    if (!id.empty() && !name.empty()) out.push_back({std::move(id), std::move(name)});
                }
            }
        }
    }
    if (needUninit) CoUninitialize();
    return out;
}

VoiceWorker::VoiceWorker() {
    InitializeCriticalSection(&lock_);
}

VoiceWorker::~VoiceWorker() {
    stop();
    DeleteCriticalSection(&lock_);
}

bool VoiceWorker::start(const WorkerConfig& cfg) {
    stop();
    if (!shouldStart(cfg.settings, true, cfg.serverVoice, cfg.playerId, cfg.token)) return false;
    if (!cfg.serverIp || !cfg.serverPort) return false;
    stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!stopEvent_) return false;
    {
        LockGuard g(lock_);
        cfg_ = cfg;
        live_ = cfg.settings;
        muted_ = false;
        deafened_ = false;
        devicesDirty_ = false;
        active_ = true;
        lastStats_ = {};
        lastStatsLine_.clear();
        deviceNote_.clear();
    }
    thread_ = CreateThread(nullptr, 0, &VoiceWorker::threadEntry, this, 0, nullptr);
    if (!thread_) {
        CloseHandle(stopEvent_);
        stopEvent_ = nullptr;
        LockGuard g(lock_);
        active_ = false;
        return false;
    }
    return true;
}

void VoiceWorker::update(const Settings& s, bool muted, bool deafened) {
    if (s.mode == Mode::Off) {
        stop();
        return;
    }
    LockGuard g(lock_);
    if (!active_) return;
    if (live_.inputDevice != s.inputDevice || live_.outputDevice != s.outputDevice) {
        devicesDirty_ = true;
    }
    live_ = s;
    muted_ = muted;
    deafened_ = deafened;
}

void VoiceWorker::stop() {
    if (stopEvent_) SetEvent(stopEvent_);
    if (thread_) {
        // The loop wakes at least every 10 ms; the thread uses this object, so never stop waiting.
        WaitForSingleObject(thread_, INFINITE);
        CloseHandle(thread_);
        thread_ = nullptr;
    }
    if (stopEvent_) {
        CloseHandle(stopEvent_);
        stopEvent_ = nullptr;
    }
    LockGuard g(lock_);
    active_ = false;
    lastStats_.attached = false;
}

bool VoiceWorker::running() const {
    LockGuard g(lock_);
    return active_;
}

ClientStats VoiceWorker::stats() const {
    LockGuard g(lock_);
    return lastStats_;
}

std::string VoiceWorker::statsLine() const {
    LockGuard g(lock_);
    return lastStatsLine_;
}

std::string VoiceWorker::statusText() const {
    LockGuard g(lock_);
    if (!active_) return {};
    std::string mode = live_.mode == Mode::PushToTalk
        ? std::string("Push to talk, ") + pttKeyLabel(live_.pttKey)
        : std::string("Voice activation");
    if (muted_) mode += ", muted";
    if (deafened_) mode += ", deafened";
    std::string out = lastStats_.attached
        ? "Voice: connected (" + mode + ")"
        : "Voice: waiting for your game on the relay (" + mode + ")";
    if (!deviceNote_.empty()) out += " [" + deviceNote_ + "]";
    return out;
}

DWORD WINAPI VoiceWorker::threadEntry(void* param) {
    static_cast<VoiceWorker*>(param)->run();
    return 0;
}

void VoiceWorker::run() {
    const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool needUninit = SUCCEEDED(co);

    WorkerConfig cfg;
    Settings cur;
    bool muted = false, deafened = false;
    {
        LockGuard g(lock_);
        cfg = cfg_;
        cur = live_;
        muted = muted_;
        deafened = deafened_;
    }

    SOCKET sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock != INVALID_SOCKET) {
        sockaddr_in bindAddr{};
        bindAddr.sin_family = AF_INET;
        bindAddr.sin_addr.s_addr = (cfg.serverIp >> 24) == 127 ? htonl(0x7f000001u) : INADDR_ANY;
        bindAddr.sin_port = 0;
        if (bind(sock, reinterpret_cast<sockaddr*>(&bindAddr), sizeof(bindAddr)) != 0) {
            closesocket(sock);
            sock = INVALID_SOCKET;
        } else {
            u_long nb = 1;
            ioctlsocket(sock, FIONBIO, &nb);
        }
    }

    if (sock == INVALID_SOCKET) {
        LockGuard g(lock_);
        deviceNote_ = "UDP socket unavailable";
        active_ = false;
        if (needUninit) CoUninitialize();
        return;
    }

    sockaddr_in dest{};
    dest.sin_family = AF_INET;
    dest.sin_addr.s_addr = htonl(cfg.serverIp);
    dest.sin_port = htons(cfg.serverPort);

    ClientConfig clientCfg;
    clientCfg.playerId = cfg.playerId;
    if (!randomNonce(clientCfg.sessionNonce)) {
        closesocket(sock);
        LockGuard g(lock_);
        deviceNote_ = "random generator unavailable";
        active_ = false;
        if (needUninit) CoUninitialize();
        return;
    }
    clientCfg.serverIp = cfg.serverIp;
    clientCfg.serverPort = cfg.serverPort;
    clientCfg.token = cfg.token;
    clientCfg.mode = cur.mode;
    clientCfg.volume = cur.volume;
    Client client(clientCfg);
    client.setMuted(muted);
    client.setDeafened(deafened);

    ComPtr<IMMDeviceEnumerator> enumerator;
    if (needUninit || co == RPC_E_CHANGED_MODE) {
        CoCreateInstance(CLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL, IID_IMMDeviceEnumerator,
                         reinterpret_cast<void**>(enumerator.put()));
    }

    CaptureStream cap;
    RenderStream ren;
    uint64_t nextRetryAt = 0;
    uint64_t nextRenderAt = GetTickCount64();
    uint64_t lastStatsPublish = 0;
    std::vector<Buffer> outgoing;
    std::vector<Pcm> capturedFrames;

    auto reopenDevices = [&](uint64_t now, bool forceBoth) {
        if (forceBoth) {
            cap.close();
            ren.close();
            client.clearAudio();
        }
        std::string note;
        if (enumerator) {
            if (!cap.open && !cap.init(enumerator.p, cur.inputDevice)) note += "no mic";
            if (!ren.open) {
                if (!ren.init(enumerator.p, cur.outputDevice)) note += (note.empty() ? "no speaker" : ", no speaker");
                else nextRenderAt = now;
            }
        } else {
            note = "audio unavailable";
        }
        nextRetryAt = (!cap.open || !ren.open) ? now + 1500 : 0;
        LockGuard g(lock_);
        deviceNote_ = note;
    };

    reopenDevices(GetTickCount64(), true);

    bool capsHeld = false;
    while (WaitForSingleObject(stopEvent_, 0) == WAIT_TIMEOUT) {
        bool wantReopen = false;
        {
            LockGuard g(lock_);
            if (devicesDirty_) {
                devicesDirty_ = false;
                wantReopen = true;
            }
            if (cur.mode != live_.mode) client.setMode(live_.mode);
            if (cur.volume != live_.volume) client.setVolume(live_.volume);
            if (muted != muted_) client.setMuted(muted_);
            if (deafened != deafened_) client.setDeafened(deafened_);
            cur = live_;
            muted = muted_;
            deafened = deafened_;
        }
        if (cur.mode == Mode::Off) break;

        uint64_t now = GetTickCount64();
        if (wantReopen || (nextRetryAt && now >= nextRetryAt)) {
            reopenDevices(now, wantReopen);
            if (wantReopen) nextRenderAt = now;
        }

        // Wait on stop + available audio events (10 ms cap keeps UDP and timers responsive).
        HANDLE waits[3];
        DWORD waitCount = 0;
        waits[waitCount++] = stopEvent_;
        if (cap.open && cap.event) waits[waitCount++] = cap.event;
        if (ren.open && ren.event) waits[waitCount++] = ren.event;
        DWORD signaled = WaitForMultipleObjects(waitCount, waits, FALSE, 10);
        if (signaled == WAIT_OBJECT_0) break;

        now = GetTickCount64();

        // Drain incoming UDP datagrams (bounded per wakeup).
        for (int i = 0; i < 64; ++i) {
            uint8_t buf[512];
            sockaddr_in from{};
            int fromLen = sizeof(from);
            int n = recvfrom(sock, reinterpret_cast<char*>(buf), int(sizeof(buf)), 0,
                             reinterpret_cast<sockaddr*>(&from), &fromLen);
            if (n <= 0) break;
            if (from.sin_family != AF_INET) continue;
            client.onDatagram(ntohl(from.sin_addr.s_addr), ntohs(from.sin_port), buf, size_t(n), now);
        }

        // Periodic ATTACH / timeout housekeeping.
        client.tick(now, outgoing);
        sendPackets(sock, dest, outgoing);

        // Drain WASAPI capture packets, resample to 8 kHz mono 20 ms frames, gate and encode.
        if (cap.open) {
            UINT32 packetLength = 0;
            HRESULT hr = cap.capture->GetNextPacketSize(&packetLength);
            while (SUCCEEDED(hr) && packetLength > 0) {
                BYTE* data = nullptr;
                UINT32 frames = 0;
                DWORD flags = 0;
                hr = cap.capture->GetBuffer(&data, &frames, &flags, nullptr, nullptr);
                if (FAILED(hr)) break;
                if (flags & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY) {
                    cap.resampler.reset();
                }
                const bool silent = (flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0;
                capturedFrames.clear();
                cap.resampler.push(data, frames, silent, capturedFrames);
                cap.capture->ReleaseBuffer(frames);

                const bool pttPressed = (cur.mode == Mode::PushToTalk) && ((GetAsyncKeyState(int(cur.pttKey)) & 0x8000) != 0);
                // Caps Lock as the talk key: its light goes back to what it was, or the next chat line would be all capitals.
                if (cur.pttKey == VK_CAPITAL && cur.mode == Mode::PushToTalk) {
                    if (capsHeld && !pttPressed) {
                        keybd_event(VK_CAPITAL, 0x3a, 0, 0);
                        keybd_event(VK_CAPITAL, 0x3a, KEYEVENTF_KEYUP, 0);
                    }
                    capsHeld = pttPressed;
                }
                uint64_t frameNow = GetTickCount64();
                // Discard capture backlog if disconnected; never transmit stale audio after reconnection.
                if (!client.attached()) {
                    cap.resampler.reset();
                } else {
                    for (const auto& pcm : capturedFrames) {
                        client.onCaptureFrame(pcm, pttPressed, frameNow, outgoing);
                    }
                    sendPackets(sock, dest, outgoing);
                }
                hr = cap.capture->GetNextPacketSize(&packetLength);
            }
            if (hr == AUDCLNT_E_DEVICE_INVALIDATED || hr == AUDCLNT_E_SERVICE_NOT_RUNNING) {
                cap.close();
                nextRetryAt = now + 1000;
            }
        }

        // Render on the device's demand: keep about RenderTargetMs of audio queued, write only
        // what the queue can fill (a short queue underruns the device instead of padding silence
        // mid-stream), and restart the playout clock when it slips (a missed wakeup drops backlog).
        if (ren.open) {
            now = GetTickCount64();
            if (renderClockSlipped(now, nextRenderAt)) {
                nextRenderAt = now;
                ren.resampler.reset();
            }
            UINT32 padding = 0;
            HRESULT hr = ren.client->GetCurrentPadding(&padding);
            if (SUCCEEDED(hr) && padding <= ren.bufferFrames) {
                unsigned need = renderFramesNeeded(padding, ren.resampler.queuedSamples(),
                                                   ren.resampler.format().sampleRate, RenderTargetMs);
                while (need--) {
                    // The mixer's due time is when the frame is queued (nextRenderAt runs ahead by the
                    // device queue), so the jitter budget is not spent on the endpoint buffer.
                    const uint64_t due = nextRenderAt > RenderTargetMs ? nextRenderAt - RenderTargetMs : 0;
                    auto mixed = client.renderFrame(std::min(due, now));
                    ren.resampler.pushFrame(mixed, 100); // volume already applied in Client::renderFrame
                    nextRenderAt += FrameMs;
                }
                const size_t write = std::min<size_t>(ren.bufferFrames - padding, ren.resampler.readyFrames());
                if (write > 0) {
                    BYTE* outBuf = nullptr;
                    hr = ren.render->GetBuffer(UINT32(write), &outBuf);
                    if (SUCCEEDED(hr) && outBuf) {
                        ren.resampler.pull(outBuf, write);
                        ren.render->ReleaseBuffer(UINT32(write), 0);
                    }
                }
            }
            if (hr == AUDCLNT_E_DEVICE_INVALIDATED || hr == AUDCLNT_E_SERVICE_NOT_RUNNING) {
                ren.close();
                nextRetryAt = now + 1000;
            }
        }

        if (now - lastStatsPublish >= 250) {
            lastStatsPublish = now;
            auto st = client.stats();
            auto line = client.statsLine();
            LockGuard g(lock_);
            lastStats_ = st;
            lastStatsLine_ = std::move(line);
        }
    }

    // Clean teardown: DETACH, close devices, close socket, uninitialize COM.
    outgoing.clear();
    client.detach(outgoing);
    sendPackets(sock, dest, outgoing);
    cap.close();
    ren.close();
    closesocket(sock);
    enumerator.reset();
    if (needUninit) CoUninitialize();

    auto finalStats = client.stats();
    auto finalLine = client.statsLine();
    LockGuard g(lock_);
    lastStats_ = finalStats;
    lastStatsLine_ = std::move(finalLine);
    active_ = false;
}

} // namespace ds::voice
#endif
