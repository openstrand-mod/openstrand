#include "voice_client.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <sstream>

namespace ds::voice {
namespace {
constexpr double Pi = 3.14159265358979323846;
constexpr uint64_t AttachIntervalMs = 500;
constexpr uint64_t MaxRttForClockMs = 2000;
constexpr size_t MaxRenderQueueSamples = Samples * 4;

std::string trim(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r')) ++b;
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r')) --e;
    return s.substr(b, e - b);
}

std::string readLauncherIniKey(const std::string& ini, const std::string& key) {
    std::istringstream in(ini);
    std::string row;
    bool inside = false;
    while (std::getline(in, row)) {
        row = trim(row);
        if (!row.empty() && row[0] == '[') { inside = (row == "[launcher]"); continue; }
        auto eq = row.find('=');
        if (inside && eq != std::string::npos && trim(row.substr(0, eq)) == key)
            return trim(row.substr(eq + 1));
    }
    return {};
}

bool cleanDeviceId(const std::string& s) {
    if (s.size() > 256) return false;
    for (unsigned char c : s) if (c < 0x20 || c == 0x7f) return false;
    return true;
}

float readMonoSample(const uint8_t* ptr, uint16_t channels, SampleFormat fmt) {
    double sum = 0.0;
    for (uint16_t c = 0; c < channels; ++c) {
        if (fmt == SampleFormat::Float32) {
            float v = 0.0f;
            std::memcpy(&v, ptr + size_t(c) * 4, 4);
            if (!std::isfinite(v)) v = 0.0f;
            sum += std::clamp(double(v), -1.0, 1.0);
        } else if (fmt == SampleFormat::Int16) {
            int16_t v = 0;
            std::memcpy(&v, ptr + size_t(c) * 2, 2);
            sum += double(v) / 32768.0;
        } else {
            int32_t v = 0;
            std::memcpy(&v, ptr + size_t(c) * 4, 4);
            sum += double(v) / 2147483648.0;
        }
    }
    return float(std::clamp(sum / double(channels), -1.0, 1.0));
}

void writeSample(uint8_t* ptr, uint16_t channels, SampleFormat fmt, float mono) {
    float clamped = std::clamp(mono, -1.0f, 1.0f);
    for (uint16_t c = 0; c < channels; ++c) {
        if (fmt == SampleFormat::Float32) {
            std::memcpy(ptr + size_t(c) * 4, &clamped, 4);
        } else if (fmt == SampleFormat::Int16) {
            int32_t s = int32_t(std::lround(double(clamped) * 32767.0));
            int16_t v = int16_t(std::clamp<int32_t>(s, -32768, 32767));
            std::memcpy(ptr + size_t(c) * 2, &v, 2);
        } else {
            int64_t s = int64_t(std::llround(double(clamped) * 2147483647.0));
            int32_t v = int32_t(std::clamp<int64_t>(s, -2147483648ll, 2147483647ll));
            std::memcpy(ptr + size_t(c) * 4, &v, 4);
        }
    }
}

size_t bytesPerSample(SampleFormat fmt) {
    return fmt == SampleFormat::Int16 ? 2 : 4;
}
} // namespace

const std::vector<PttOption>& pttOptions() {
    static const std::vector<PttOption> opts = {
        {0x14, "CAPS", "Caps Lock"},
        {0xA5, "RALT", "Right Alt"},
        {0x54, "T", "T (also the game's camera)"},
        {0x73, "F4", "F4 (also the group panel)"},
        {0x05, "MOUSE4", "Mouse 4 (also the game's blow)"},
        {0x06, "MOUSE5", "Mouse 5 (also the game's kind of ammunition)"},
    };
    return opts;
}

Mode parseMode(const std::string& text) {
    if (text == "ptt") return Mode::PushToTalk;
    if (text == "vad") return Mode::Activity;
#ifndef MUTANT_VOICE_SETTINGS_DEFAULT
    return Mode::Off;
#else
    return text == "off" ? Mode::Off : Mode::Activity;
#endif
}

const char* modeName(Mode m) {
    switch (m) {
    case Mode::PushToTalk: return "ptt";
    case Mode::Activity: return "vad";
    case Mode::Off: default: return "off";
    }
}

unsigned parsePttKey(const std::string& text) {
    for (const auto& o : pttOptions()) if (text == o.key) return o.vk;
    return DefaultPttVk;
}

const char* pttKeyName(unsigned vk) {
    for (const auto& o : pttOptions()) if (o.vk == vk) return o.key;
    return "CAPS";
}

const char* pttKeyLabel(unsigned vk) {
    for (const auto& o : pttOptions()) if (o.vk == vk) return o.label;
    return "Caps Lock";
}

unsigned clampVolume(int percent) {
    return unsigned(std::clamp(percent, 0, 200));
}

Settings settingsFromIni(const std::string& ini) {
    Settings s;
    s.mode = parseMode(readLauncherIniKey(ini, "voice_mode"));
    s.pttKey = parsePttKey(readLauncherIniKey(ini, "voice_ptt"));
    auto vol = readLauncherIniKey(ini, "voice_volume");
    if (!vol.empty() && vol.size() <= 4 && vol.find_first_not_of("0123456789") == std::string::npos) {
        s.volume = clampVolume(int(std::stoul(vol)));
    }
    auto inDev = readLauncherIniKey(ini, "voice_input");
    if (cleanDeviceId(inDev)) s.inputDevice = inDev;
    auto outDev = readLauncherIniKey(ini, "voice_output");
    if (cleanDeviceId(outDev)) s.outputDevice = outDev;
    return s;
}

std::vector<std::pair<std::string, std::string>> settingsPairs(const Settings& s) {
    return {
        {"voice_mode", modeName(s.mode)},
        {"voice_ptt", pttKeyName(s.pttKey)},
        {"voice_volume", std::to_string(clampVolume(int(s.volume)))},
        {"voice_input", cleanDeviceId(s.inputDevice) ? s.inputDevice : std::string()},
        {"voice_output", cleanDeviceId(s.outputDevice) ? s.outputDevice : std::string()},
    };
}

bool shouldStart(const Settings& s, bool isGroup, bool serverVoice, uint64_t playerId, const std::string& token) {
    if (!isGroup || !playerId || !tokenText(token)) return false;
#ifndef MUTANT_VOICE_OPTIN
    if (s.mode == Mode::Off) return false;
#else
    (void)s;
#endif
#ifndef MUTANT_VOICE_SERVER_OFF
    if (!serverVoice) return false;
#else
    (void)serverVoice;
#endif
    return true;
}

bool CaptureResampler::configure(const AudioFormat& fmt) {
    if (!fmt.valid()) return false;
    fmt_ = fmt;
    configured_ = true;
    step_ = double(fmt.sampleRate) / 8000.0;
    kernel_.clear();
    if (fmt.sampleRate == 8000) {
        half_ = 0;
        kernel_.push_back(1.0f);
    } else {
        half_ = std::clamp<size_t>(size_t(std::ceil(4.0 * step_)), 8, 64);
        const size_t taps = 2 * half_ + 1;
        kernel_.resize(taps);
        const double fc = 3600.0 / double(fmt.sampleRate);
        double sum = 0.0;
        for (size_t i = 0; i < taps; ++i) {
            double n = double(i) - double(half_);
            double sinc = (n == 0.0) ? 2.0 * fc : std::sin(2.0 * Pi * fc * n) / (Pi * n);
            double w = 0.54 - 0.46 * std::cos(2.0 * Pi * double(i) / double(taps - 1));
            double v = sinc * w;
            kernel_[i] = float(v);
            sum += v;
        }
        if (sum > 0.0) for (auto& k : kernel_) k = float(double(k) / sum);
    }
    reset();
    return true;
}

void CaptureResampler::reset() {
    phase_ = 0.0;
    ring_.assign(half_, 0.0f);
#ifndef MUTANT_VOICE_RESET_BACKLOG
    accumCount_ = 0;
    accum_.fill(0);
#endif
}

void CaptureResampler::push(const void* data, size_t frames, bool silent, std::vector<Pcm>& outFrames) {
    if (!configured_ || frames == 0) return;
    const size_t stride = size_t(fmt_.channels) * bytesPerSample(fmt_.format);
    const auto* bytes = static_cast<const uint8_t*>(data);
    ring_.reserve(ring_.size() + frames);
    if (silent || !bytes) {
        ring_.insert(ring_.end(), frames, 0.0f);
    } else {
        for (size_t i = 0; i < frames; ++i) {
            ring_.push_back(readMonoSample(bytes + i * stride, fmt_.channels, fmt_.format));
        }
    }
    const size_t taps = kernel_.size();
    while (true) {
        size_t k = size_t(phase_);
        if (taps == 1) {
            if (k >= ring_.size()) break;
        } else {
            if (k + taps >= ring_.size()) break;
        }
        float y = 0.0f;
        if (taps == 1) {
            y = ring_[k];
        } else {
#ifndef MUTANT_VOICE_ANTIALIAS
            double y0 = 0.0, y1 = 0.0;
            for (size_t t = 0; t < taps; ++t) {
                y0 += double(ring_[k + t]) * double(kernel_[t]);
                y1 += double(ring_[k + 1 + t]) * double(kernel_[t]);
            }
            double frac = phase_ - double(k);
            y = float(y0 + frac * (y1 - y0));
#else
            y = ring_[k + half_];
#endif
        }
        int32_t sample = int32_t(std::lround(std::clamp(double(y), -1.0, 1.0) * 32767.0));
        accum_[accumCount_++] = int16_t(std::clamp<int32_t>(sample, -32768, 32767));
        if (accumCount_ == Samples) {
            outFrames.push_back(accum_);
            accumCount_ = 0;
        }
        phase_ += step_;
    }
    size_t drop = size_t(phase_);
    if (drop >= 256) {
        ring_.erase(ring_.begin(), ring_.begin() + std::ptrdiff_t(drop));
        phase_ -= double(drop);
    }
}

bool RenderResampler::configure(const AudioFormat& fmt) {
    if (!fmt.valid()) return false;
    fmt_ = fmt;
    configured_ = true;
    step_ = 8000.0 / double(fmt.sampleRate);
    reset();
    return true;
}

void RenderResampler::reset() {
    phase_ = 0.0;
    queue_.clear();
    head_ = 0;
}

void RenderResampler::pushFrame(const Pcm& pcm, unsigned volumePercent) {
    if (!configured_) return;
    const double scale = double(clampVolume(int(volumePercent))) / 100.0 / 32768.0;
    if (head_ > 0 && head_ >= 256) {
        queue_.erase(queue_.begin(), queue_.begin() + std::ptrdiff_t(head_));
        head_ = 0;
    }
    for (auto s : pcm) {
        queue_.push_back(float(std::clamp(double(s) * scale, -1.0, 1.0)));
    }
    const size_t avail = queue_.size() - head_;
    if (avail > MaxRenderQueueSamples) {
        head_ += (avail - MaxRenderQueueSamples);
        phase_ = 0.0;
    }
}

size_t RenderResampler::readyFrames() const {
    if (!configured_) return 0;
    const size_t queued = queue_.size() - head_;
#ifdef MUTANT_VOICE_RENDER_UNDERRUN
    return size_t(double(queued) / step_); // counts the last sample as if it could be interpolated
#else
    if (queued < 2) return 0;
    const double x = (double(queued) - 1.0 - phase_) / step_;
    if (x <= 0.0) return 0;
    return size_t(std::ceil(x - 1e-9));
#endif
}

unsigned renderFramesNeeded(uint32_t deviceQueuedFrames, size_t resamplerQueued8k, uint32_t endpointRate, unsigned targetMs) {
    if (endpointRate == 0) return 0;
    const double bufferedMs = double(deviceQueuedFrames) * 1000.0 / double(endpointRate) + double(resamplerQueued8k) / 8.0;
    if (bufferedMs >= double(targetMs)) return 0;
    const double need = std::ceil((double(targetMs) - bufferedMs) / double(FrameMs));
    return unsigned(std::min(need, 4.0));
}

bool renderClockSlipped(uint64_t localNowMs, uint64_t nextRenderAtMs) {
    // Steady state: nextRenderAt runs about RenderTargetMs ahead of now.
    return nextRenderAtMs + 2 * FrameMs < localNowMs || nextRenderAtMs > localNowMs + 3 * RenderTargetMs;
}

void RenderResampler::pull(void* outData, size_t frames) {
    if (!configured_ || !outData || frames == 0) return;
    const size_t stride = size_t(fmt_.channels) * bytesPerSample(fmt_.format);
    auto* bytes = static_cast<uint8_t*>(outData);
    for (size_t i = 0; i < frames; ++i) {
        float mono = 0.0f;
        const size_t avail = queue_.size() - head_;
        if (avail >= 2) {
            double frac = phase_;
            mono = float(double(queue_[head_]) * (1.0 - frac) + double(queue_[head_ + 1]) * frac);
            phase_ += step_;
            size_t adv = size_t(phase_ + 1e-12);
            if (adv > 0) {
                head_ = std::min(head_ + adv, queue_.size());
                phase_ = std::max(0.0, phase_ - double(adv));
            }
        } else if (avail == 1) {
            mono = float(double(queue_[head_]) * (1.0 - phase_));
            phase_ += step_;
            size_t adv = size_t(phase_ + 1e-12);
            if (adv > 0) {
                ++head_;
                phase_ = std::max(0.0, phase_ - double(adv));
            }
        }
        writeSample(bytes + i * stride, fmt_.channels, fmt_.format, mono);
    }
    if (head_ >= 256 || head_ == queue_.size()) {
        queue_.erase(queue_.begin(), queue_.begin() + std::ptrdiff_t(head_));
        head_ = 0;
    }
}

Client::Client(const ClientConfig& cfg)
    : cfg_(cfg), mode_(cfg.mode), volume_(clampVolume(int(cfg.volume))), mixer_(cfg.playerId, cfg.sessionNonce) {
    gate_.mode(mode_);
}

void Client::setMode(Mode m) {
    mode_ = m;
    gate_.mode(m);
    if (m == Mode::Off) mixer_.clear();
}

void Client::setVolume(unsigned percent) {
    volume_ = clampVolume(int(percent));
}

void Client::setMuted(bool muted) {
    muted_ = muted;
}

void Client::setDeafened(bool deafened) {
    deafened_ = deafened;
    if (deafened_) mixer_.clear();
}

uint64_t Client::serverNow(uint64_t localNowMs) const {
    if (!haveClock_) return 0;
    int64_t t = int64_t(localNowMs) + clockOffset_;
    return t > 0 ? uint64_t(t) : 0;
}

bool Client::onDatagram(uint32_t fromIp, uint16_t fromPort, const uint8_t* data, size_t size, uint64_t localNowMs) {
#ifndef MUTANT_VOICE_CLIENT_SOURCE
    if (fromIp != cfg_.serverIp || fromPort != cfg_.serverPort) {
        ++stats_.remoteRejects;
        return false;
    }
#else
    (void)fromIp; (void)fromPort;
#endif
    Packet p;
    if (!parse(data, size, p)) {
        ++stats_.lateOrDropped;
        return false;
    }
    if (p.type == Type::Welcome) {
        if (p.player != cfg_.playerId || p.session != cfg_.sessionNonce) {
            ++stats_.remoteRejects;
            return false;
        }
        uint64_t rtt = (attachPending_ && localNowMs >= lastAttachSent_ && localNowMs - lastAttachSent_ <= MaxRttForClockMs)
            ? (localNowMs - lastAttachSent_) : 0;
        int64_t sampleOffset = int64_t(p.stamp) - int64_t(localNowMs - rtt / 2);
        if (!haveClock_ || std::llabs(sampleOffset - clockOffset_) > 100) {
            clockOffset_ = sampleOffset;
            haveClock_ = true;
        } else {
            clockOffset_ += (sampleOffset - clockOffset_) / 4;
        }
        attachPending_ = false;
        stats_.attached = true;
        lastWelcome_ = localNowMs;
        ++stats_.welcomesReceived;
        return true;
    }
    if (p.type == Type::Deliver) {
        if (!stats_.attached || !haveClock_ || mode_ == Mode::Off || deafened_) {
            ++stats_.lateOrDropped;
            return false;
        }
        uint64_t now = serverNow(localNowMs);
        if (!mixer_.push(p, now)) {
            ++stats_.lateOrDropped;
            return false;
        }
        ++stats_.receivedFrames;
        stats_.lastGain = p.gain;
        stats_.lastQueueDepth = mixer_.queued();
        return true;
    }
    ++stats_.remoteRejects;
    return false;
}

void Client::tick(uint64_t localNowMs, std::vector<Buffer>& out) {
    if (mode_ == Mode::Off) {
        if (stats_.attached) detach(out);
        return;
    }
#ifndef MUTANT_VOICE_CLIENT_TIMEOUT
    if (stats_.attached && (localNowMs < lastWelcome_ || localNowMs - lastWelcome_ > AttachTimeoutMs)) {
        stats_.attached = false;
        mixer_.clear();
        stats_.lastQueueDepth = 0;
        ++stats_.resets;
    }
#endif
    if (!lastAttachSent_ || localNowMs < lastAttachSent_ || localNowMs - lastAttachSent_ >= AttachIntervalMs) {
        Packet a;
        a.type = Type::Attach;
        a.player = cfg_.playerId;
        a.session = cfg_.sessionNonce;
        a.token = cfg_.token;
        auto bytes = encode(a);
        if (!bytes.empty()) {
            out.push_back(std::move(bytes));
            lastAttachSent_ = localNowMs;
            attachPending_ = true;
            ++stats_.attachesSent;
        }
    }
}

bool Client::onCaptureFrame(const Pcm& pcm, bool pttPressed, uint64_t localNowMs, std::vector<Buffer>& out) {
    ++stats_.capturedFrames;
    if (mode_ == Mode::Off || muted_ || !stats_.attached || !haveClock_) return false;
    uint64_t now = serverNow(localNowMs);
    if (!gate_.capture(pcm, pttPressed, now)) return false;
    Packet a;
    a.type = Type::Audio;
    a.player = cfg_.playerId;
    a.session = cfg_.sessionNonce;
    a.stamp = now;
    a.sequence = ++sequence_;
    a.audio = compress(pcm);
    auto bytes = encode(a);
    if (bytes.empty()) return false;
    out.push_back(std::move(bytes));
    ++stats_.encodedFrames;
    ++stats_.sentFrames;
    return true;
}

Pcm Client::renderFrame(uint64_t localNowMs) {
    ++stats_.renderedFrames;
    if (mode_ == Mode::Off || deafened_ || !stats_.attached || !haveClock_) {
        stats_.lastQueueDepth = 0;
        return Pcm{};
    }
    auto pcm = mixer_.render(serverNow(localNowMs));
    stats_.lastQueueDepth = mixer_.queued();
#ifndef MUTANT_VOICE_VOLUME
    if (volume_ != 100) {
        for (auto& s : pcm) {
            int64_t scaled = int64_t(s) * int64_t(volume_) / 100;
            s = int16_t(std::clamp<int64_t>(scaled, -32768, 32767));
        }
    }
#endif
    return pcm;
}

void Client::detach(std::vector<Buffer>& out) {
    if (stats_.attached || lastAttachSent_) {
        Packet d;
        d.type = Type::Detach;
        d.player = cfg_.playerId;
        d.session = cfg_.sessionNonce;
        auto bytes = encode(d);
        if (!bytes.empty()) out.push_back(std::move(bytes));
    }
    stats_.attached = false;
    attachPending_ = false;
    lastAttachSent_ = 0;
    mixer_.clear();
    stats_.lastQueueDepth = 0;
}

void Client::clearAudio() {
    mixer_.clear();
    stats_.lastQueueDepth = 0;
    ++stats_.resets;
}

std::string Client::statsLine() const {
    return "voice attached=" + std::string(stats_.attached ? "1" : "0") +
           " mode=" + modeName(mode_) +
           " cap=" + std::to_string(stats_.capturedFrames) +
           " enc=" + std::to_string(stats_.encodedFrames) +
           " sent=" + std::to_string(stats_.sentFrames) +
           " recv=" + std::to_string(stats_.receivedFrames) +
           " ren=" + std::to_string(stats_.renderedFrames) +
           " drop=" + std::to_string(stats_.lateOrDropped) +
           " rej=" + std::to_string(stats_.remoteRejects) +
           " rst=" + std::to_string(stats_.resets) +
           " gain=" + std::to_string(stats_.lastGain) +
           " q=" + std::to_string(stats_.lastQueueDepth);
}

} // namespace ds::voice
