#pragma once
// Socket-free, audio-device-free launcher voice client: settings, anti-aliased resampling,
// clock synchronization and bounded UDP protocol state machine. See VOICE.md.
#include "voice.h"
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace ds::voice {

struct PttOption {
    unsigned vk;
    const char* key;
    const char* label;
};

// Keys chosen to avoid Death Stranding PC gameplay controls and mod bindings
// (mod uses F1/F2/F3/B/J/K/L/P/U/Y).
const std::vector<PttOption>& pttOptions();
constexpr unsigned DefaultPttVk = 0x14; // Caps Lock: the game uses T for its camera and none of its keys is Caps Lock

struct Settings {
    Mode mode = Mode::Off;         // opt-in: always Off by default
    unsigned pttKey = DefaultPttVk;
    unsigned volume = 100;         // playback volume percent: 0..200
    std::string inputDevice;       // "" = system default capture endpoint
    std::string outputDevice;      // "" = system default render endpoint
};

Mode parseMode(const std::string& text);
const char* modeName(Mode m);
unsigned parsePttKey(const std::string& text);
const char* pttKeyName(unsigned vk);
const char* pttKeyLabel(unsigned vk);
unsigned clampVolume(int percent);
Settings settingsFromIni(const std::string& ini);
std::vector<std::pair<std::string, std::string>> settingsPairs(const Settings& s);

// Voice worker may open sockets/devices ONLY when the player opted in, the session is group play,
// the server's policy allows voice, and the session has valid relay credentials.
bool shouldStart(const Settings& s, bool isGroup, bool serverVoice, uint64_t playerId, const std::string& token);

enum class SampleFormat : uint8_t { Float32, Int16, Int32 };

struct AudioFormat {
    uint32_t sampleRate = 48000;
    uint16_t channels = 2;
    SampleFormat format = SampleFormat::Float32;
    bool valid() const { return sampleRate >= 8000 && sampleRate <= 192000 && channels >= 1 && channels <= 8; }
};

// Converts endpoint audio (8..192 kHz, 1..8 channels, float32/int16/int32) to 8 kHz mono PCM
// with Hamming-windowed sinc anti-alias filtering and exact 160-sample frame aggregation.
class CaptureResampler {
public:
    bool configure(const AudioFormat& fmt);
    void reset();
    void push(const void* data, size_t frames, bool silent, std::vector<Pcm>& outFrames);
    const AudioFormat& format() const { return fmt_; }
    size_t pendingSamples() const { return accumCount_; }
private:
    AudioFormat fmt_{};
    bool configured_ = false;
    double step_ = 1.0;
    double phase_ = 0.0;
    size_t half_ = 0;
    std::vector<float> kernel_;
    std::vector<float> ring_;
    Pcm accum_{};
    size_t accumCount_ = 0;
};

// Upsamples 8 kHz mono PCM frames to endpoint format with volume scaling and bounded buffering.
class RenderResampler {
public:
    bool configure(const AudioFormat& fmt);
    void reset();
    void pushFrame(const Pcm& pcm, unsigned volumePercent = 100);
    void pull(void* outData, size_t frames);
    // Endpoint frames pull() can write from queued audio alone, without padding silence: the
    // device layer writes only these, so a short queue becomes a device underrun, never a gap
    // inserted mid-stream.
    size_t readyFrames() const;
    const AudioFormat& format() const { return fmt_; }
    size_t queuedSamples() const { return queue_.size() - head_; }
private:
    AudioFormat fmt_{};
    bool configured_ = false;
    double step_ = 1.0;
    double phase_ = 0.0;
    std::vector<float> queue_;
    size_t head_ = 0;
};

// Playback pacing, driven by the device's demand rather than a wall-clock timer.
// How many 20 ms mixer frames to render now so the endpoint (its queued frames plus the
// resampler's queue) holds at least targetMs of audio; at most 4 per call.
unsigned renderFramesNeeded(uint32_t deviceQueuedFrames, size_t resamplerQueued8k, uint32_t endpointRate, unsigned targetMs);
// The mixer's playout clock has drifted from local time (the device stalled, or ran fast):
// the caller drops its render backlog and restarts the clock at now.
bool renderClockSlipped(uint64_t localNowMs, uint64_t nextRenderAtMs);
constexpr unsigned RenderTargetMs = 40;

struct ClientConfig {
    uint64_t playerId = 0;
    uint64_t sessionNonce = 0;
    uint32_t serverIp = 0;
    uint16_t serverPort = 0;
    std::string token;
    Mode mode = Mode::Off;
    unsigned volume = 100;
};

struct ClientStats {
    uint64_t attachesSent = 0;
    uint64_t welcomesReceived = 0;
    uint64_t capturedFrames = 0;
    uint64_t encodedFrames = 0;
    uint64_t sentFrames = 0;
    uint64_t receivedFrames = 0;
    uint64_t renderedFrames = 0;
    uint64_t lateOrDropped = 0;
    uint64_t remoteRejects = 0;
    uint64_t resets = 0;
    uint16_t lastGain = 0;
    size_t lastQueueDepth = 0;
    bool attached = false;
};

// Pure protocol & clock-sync state machine driven by the UDP/WASAPI worker (or socket tests).
// All timestamps passed to Client methods are local monotonic milliseconds; Client maps them
// to the server clock from timed ATTACH/WELCOME exchanges.
class Client {
public:
    explicit Client(const ClientConfig& cfg);
    void setMode(Mode m);
    void setVolume(unsigned percent);
    void setMuted(bool muted);
    void setDeafened(bool deafened);
    Mode mode() const { return mode_; }
    unsigned volume() const { return volume_; }
    bool muted() const { return muted_; }
    bool deafened() const { return deafened_; }
    bool attached() const { return stats_.attached; }
    bool haveClock() const { return haveClock_; }
    uint64_t serverNow(uint64_t localNowMs) const;

    bool onDatagram(uint32_t fromIp, uint16_t fromPort, const uint8_t* data, size_t size, uint64_t localNowMs);
    void tick(uint64_t localNowMs, std::vector<Buffer>& out);
    bool onCaptureFrame(const Pcm& pcm, bool pttPressed, uint64_t localNowMs, std::vector<Buffer>& out);
    Pcm renderFrame(uint64_t localNowMs);
    void detach(std::vector<Buffer>& out);
    void clearAudio();

    const ClientStats& stats() const { return stats_; }
    // Counters and state only: never includes tokens, audio payloads, or remote addresses.
    std::string statsLine() const;
private:
    ClientConfig cfg_;
    Mode mode_ = Mode::Off;
    unsigned volume_ = 100;
    bool muted_ = false;
    bool deafened_ = false;
    Gate gate_;
    Mixer mixer_;
    uint32_t sequence_ = 0;
    bool haveClock_ = false;
    int64_t clockOffset_ = 0;
    bool attachPending_ = false;
    uint64_t lastAttachSent_ = 0;
    uint64_t lastWelcome_ = 0;
    ClientStats stats_{};
};

} // namespace ds::voice
