#pragma once
// Thin Windows WASAPI + UDP proximity voice worker for the launcher.
// Compiles under MinGW; no audio device is opened until start() is called after user opt-in.
// All protocol, gate, resampler and jitter logic lives in pure voice.* / voice_client.*.
#ifdef _WIN32
#include "voice_client.h"
#include <winsock2.h>
#include <windows.h>
#include <string>
#include <vector>

namespace ds::voice {

struct AudioDevice {
    std::string id;    // "" = system default
    std::string name;  // UTF-8 friendly name
};

struct WorkerConfig {
    uint64_t playerId = 0;
    uint32_t serverIp = 0;
    uint16_t serverPort = 0;
    std::string token;
    bool serverVoice = false;
    Settings settings;
};

// Enumerates active Windows audio endpoints for Settings dropdowns (always starts with Default).
std::vector<AudioDevice> listAudioDevices(bool capture);

class VoiceWorker {
public:
    VoiceWorker();
    ~VoiceWorker();
    VoiceWorker(const VoiceWorker&) = delete;
    VoiceWorker& operator=(const VoiceWorker&) = delete;

    // Starts one bounded worker thread if settings and policy allow voice; otherwise does nothing.
    bool start(const WorkerConfig& cfg);
    // Updates live settings; switching Mode::Off stops and joins the worker, releasing devices.
    void update(const Settings& s, bool muted, bool deafened);
    // Stops and joins the worker thread, sending DETACH and releasing all COM/socket resources.
    void stop();

    bool running() const;
    ClientStats stats() const;
    std::string statusText() const;
    std::string statsLine() const;

private:
    static DWORD WINAPI threadEntry(void* param);
    void run();

    mutable CRITICAL_SECTION lock_{};
    HANDLE thread_ = nullptr;
    HANDLE stopEvent_ = nullptr;
    WorkerConfig cfg_{};
    Settings live_{};
    bool muted_ = false;
    bool deafened_ = false;
    bool devicesDirty_ = false;
    bool active_ = false;
    ClientStats lastStats_{};
    std::string lastStatsLine_;
    std::string deviceNote_;
};

} // namespace ds::voice
#endif
