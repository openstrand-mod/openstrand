#include "voice_client.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "../common/test_support.h"
#ifndef _WIN32
#include <arpa/inet.h>
#include <chrono>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

using namespace ds::voice;


static double rmsPcm(const Pcm& p) {
    double e = 0;
    for (auto s : p) e += double(s) * s;
    return std::sqrt(e / double(p.size()));
}

static double rmsFloatStereo(const std::vector<float>& buf) {
    if (buf.empty()) return 0;
    double e = 0;
    for (float s : buf) e += double(s) * s;
    return std::sqrt(e / double(buf.size()));
}

#ifndef _WIN32
static uint64_t monoMs() {
    return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}

// Live UDP stand-in driver against a real openstrand-server relay on loopback.
// Usage: voice-client-test --socket-test RELAY_PORT TOKEN SPEAKER_ID LISTENER_ID
// Speaker captures 48 kHz stereo float32 400 Hz sine -> CaptureResampler -> Client -> UDP -> openstrand-server
// Listener receives UDP -> Client -> RenderResampler -> 48 kHz stereo float32 -> prints measured RMS.
static int runSocketTest(uint16_t relayPort, const std::string& token, uint64_t speakerId, uint64_t listenerId) {
    auto makeSock = []() {
        int s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (s < 0) return -1;
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(0x7f000001u);
        a.sin_port = 0;
        if (bind(s, reinterpret_cast<sockaddr*>(&a), sizeof(a)) != 0) { close(s); return -1; }
        fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
        return s;
    };
    int s1 = makeSock(), s2 = makeSock();
    if (s1 < 0 || s2 < 0) return 2;
    sockaddr_in dest{};
    dest.sin_family = AF_INET;
    dest.sin_addr.s_addr = htonl(0x7f000001u);
    dest.sin_port = htons(relayPort);

    ClientConfig c1{speakerId, 5001, 0x7f000001u, relayPort, token, Mode::PushToTalk, 100};
    ClientConfig c2{listenerId, 5002, 0x7f000001u, relayPort, token, Mode::PushToTalk, 100};
    Client speaker(c1), listener(c2);

    CaptureResampler cap;
    RenderResampler ren;
    AudioFormat fmt{48000, 2, SampleFormat::Float32};
    if (!cap.configure(fmt) || !ren.configure(fmt)) return 3;

    auto sendAll = [&](int sock, std::vector<Buffer>& out) {
        for (const auto& b : out) {
            sendto(sock, b.data(), b.size(), 0, reinterpret_cast<const sockaddr*>(&dest), sizeof(dest));
        }
        out.clear();
    };
    auto drain = [&](int sock, Client& cli, uint64_t now) {
        for (int k = 0; k < 64; ++k) {
            uint8_t buf[512];
            sockaddr_in from{};
            socklen_t len = sizeof(from);
            ssize_t n = recvfrom(sock, buf, sizeof(buf), 0, reinterpret_cast<sockaddr*>(&from), &len);
            if (n <= 0) break;
            cli.onDatagram(ntohl(from.sin_addr.s_addr), ntohs(from.sin_port), buf, size_t(n), now);
        }
    };

    // Wait up to 800 ms for both launcher clients to ATTACH and receive WELCOME.
    std::vector<Buffer> out;
    uint64_t start = monoMs();
    while (monoMs() - start < 800 && (!speaker.attached() || !listener.attached())) {
        uint64_t now = monoMs();
        speaker.tick(now, out); sendAll(s1, out);
        listener.tick(now, out); sendAll(s2, out);
        usleep(10000);
        now = monoMs();
        drain(s1, speaker, now);
        drain(s2, listener, now);
    }

    // Stream 12 frames (240 ms) of 48 kHz stereo float32 400 Hz sine wave with PTT held.
    double maxListenerRms = 0.0;
    double maxSpeakerSelfRms = 0.0;
    size_t sampleIndex = 0;
    std::vector<float> chunk48k(960 * 2); // 20 ms @ 48 kHz stereo
    std::vector<float> rendered48k(960 * 2);
    std::vector<Pcm> pcmFrames;
    for (int f = 0; f < 14; ++f) {
        uint64_t now = monoMs();
        speaker.tick(now, out); sendAll(s1, out);
        listener.tick(now, out); sendAll(s2, out);
        if (f < 10) {
            for (size_t i = 0; i < 960; ++i, ++sampleIndex) {
                float v = 0.5f * std::sin(float(sampleIndex * 2.0 * 3.141592653589793 * 400.0 / 48000.0));
                chunk48k[2 * i] = v;
                chunk48k[2 * i + 1] = v;
            }
            pcmFrames.clear();
            cap.push(chunk48k.data(), 960, false, pcmFrames);
            for (const auto& pcm : pcmFrames) {
                speaker.onCaptureFrame(pcm, true, now, out);
            }
            sendAll(s1, out);
        }
        usleep(20000);
        now = monoMs();
        drain(s1, speaker, now);
        drain(s2, listener, now);
        auto selfPcm = speaker.renderFrame(now);
        maxSpeakerSelfRms = std::max(maxSpeakerSelfRms, rmsPcm(selfPcm));
        auto rxPcm = listener.renderFrame(now);
        ren.pushFrame(rxPcm, 100);
        ren.pull(rendered48k.data(), 960);
        maxListenerRms = std::max(maxListenerRms, rmsFloatStereo(rendered48k));
    }

    const bool att1 = speaker.attached(), att2 = listener.attached();
    speaker.detach(out); sendAll(s1, out);
    listener.detach(out); sendAll(s2, out);
    close(s1);
    close(s2);

    std::printf("attached=%d,%d sent=%llu recv=%llu gain=%u listener_rms=%.4f self_rms=%.4f\n",
                int(att1), int(att2),
                static_cast<unsigned long long>(speaker.stats().sentFrames),
                static_cast<unsigned long long>(listener.stats().receivedFrames),
                unsigned(listener.stats().lastGain),
                maxListenerRms, maxSpeakerSelfRms);
    return 0;
}
#endif

int main(int argc, char** argv) {
#ifndef _WIN32
    if (argc == 6 && std::string(argv[1]) == "--socket-test") {
        return runSocketTest(uint16_t(std::stoul(argv[2])), argv[3], std::stoull(argv[4]), std::stoull(argv[5]));
    }
#else
    (void)argc; (void)argv;
#endif

    // 1. Settings defaults, strict parsing, INI round trip and opt-in gate.
    {
        Settings def;
        CHECK(def.mode == Mode::Off && def.pttKey == DefaultPttVk && def.volume == 100);
        CHECK(parseMode("") == Mode::Off && parseMode("off") == Mode::Off && parseMode("invalid") == Mode::Off);
        CHECK(parseMode("ptt") == Mode::PushToTalk && parseMode("vad") == Mode::Activity);
        CHECK(std::string(modeName(Mode::Off)) == "off" && std::string(modeName(Mode::PushToTalk)) == "ptt" && std::string(modeName(Mode::Activity)) == "vad");
        CHECK(parsePttKey("F4") == 0x73 && std::string(pttKeyName(0x73)) == "F4" && parsePttKey("BAD") == DefaultPttVk);
        // The default is a key the game does not use (T: its camera, V and Mouse 4: a blow, Z and Mouse 5: ammunition) and heads the list.
        for (unsigned used : {0x54u, 0x56u, 0x5Au, 0x05u, 0x06u, 0x73u}) CHECK(DefaultPttVk != used);
        CHECK(pttOptions()[0].vk == DefaultPttVk && parsePttKey("T") == 0x54);
        CHECK(clampVolume(-5) == 0 && clampVolume(100) == 100 && clampVolume(250) == 200);
        // Ensure no PTT option collides with existing mod keys (F1/F2/F3/B/J/K/L/P/U/Y).
        for (const auto& o : pttOptions()) {
            for (unsigned bad : {0x70u, 0x71u, 0x72u, 0x42u, 0x4Au, 0x4Bu, 0x4Cu, 0x50u, 0x55u, 0x59u}) {
                CHECK(o.vk != bad);
            }
        }
        std::string ini = "[launcher]\nvoice_mode=ptt\nvoice_ptt=MOUSE4\nvoice_volume=140\nvoice_input=mic-1\nvoice_output=spk-2\n[other]\nvoice_mode=vad\n";
        auto s = settingsFromIni(ini);
        CHECK(s.mode == Mode::PushToTalk && s.pttKey == 0x05 && s.volume == 140 && s.inputDevice == "mic-1" && s.outputDevice == "spk-2");
        auto pairs = settingsPairs(s);
        CHECK(pairs.size() == 5 && pairs[0].second == "ptt" && pairs[1].second == "MOUSE4" && pairs[2].second == "140");
        // Opt-in + server policy guard.
        Settings off;
        CHECK(!shouldStart(off, true, true, 1, "abc"));
        CHECK(!shouldStart(s, true, false, 1, "abc"));
        CHECK(!shouldStart(s, false, true, 1, "abc"));
        CHECK(!shouldStart(s, true, true, 0, "abc"));
        CHECK(!shouldStart(s, true, true, 1, ""));
        CHECK(shouldStart(s, true, true, 1, "abc"));
    }

    // 2. CaptureResampler: 48 kHz stereo float32 passband (400 Hz), anti-alias stopband (12 kHz),
    //    44.1 kHz int16, 16 kHz int32, silent flag, and reset() backlog discard.
    {
        CaptureResampler r;
        CHECK(!r.configure({4000, 2, SampleFormat::Float32}));
        CHECK(!r.configure({48000, 0, SampleFormat::Float32}));
        CHECK(r.configure({48000, 2, SampleFormat::Float32}));
        // Passband: 400 Hz sine at 48 kHz stereo float32 (0.5 amplitude -> ~16383 peak, ~11585 RMS).
        std::vector<float> tone(4800 * 2); // 100 ms = 5 frames of 20 ms
        for (size_t i = 0; i < 4800; ++i) {
            float v = 0.5f * std::sin(float(i * 2.0 * 3.141592653589793 * 400.0 / 48000.0));
            tone[2 * i] = v;
            tone[2 * i + 1] = v;
        }
        std::vector<Pcm> frames;
        r.push(tone.data(), 4800, false, frames);
        CHECK(frames.size() >= 4);
        double passRms = rmsPcm(frames[2]);
        CHECK(passRms > 10000.0 && passRms < 13000.0);

        // Stopband anti-aliasing: 9.5 kHz tone at 48 kHz (aliases to 1.5 kHz without low-pass filtering)
        // MUST be strongly attenuated (> 26 dB below passband).
        r.reset();
        for (size_t i = 0; i < 4800; ++i) {
            float v = 0.5f * std::sin(float(i * 2.0 * 3.141592653589793 * 9500.0 / 48000.0));
            tone[2 * i] = v;
            tone[2 * i + 1] = v;
        }
        frames.clear();
        r.push(tone.data(), 4800, false, frames);
        CHECK(frames.size() >= 4);
        double stopRms = rmsPcm(frames[2]);
        CHECK(stopRms < passRms / 20.0); // > 26 dB attenuation

        // Reset discards partial capture backlog (no old speech burst after discontinuity/reactivation).
        r.reset();
        std::vector<float> loud(600 * 2, 0.8f); // 12.5 ms = 100 samples at 8 kHz (partial frame)
        frames.clear();
        r.push(loud.data(), 600, false, frames);
        CHECK(frames.empty() && r.pendingSamples() > 0);
        r.reset();
        CHECK(r.pendingSamples() == 0);
        std::vector<float> zeros(1200 * 2, 0.9f); // non-zero data ignored when silent=true
        r.push(zeros.data(), 1200, true, frames);
        CHECK(frames.size() >= 1 && rmsPcm(frames[0]) == 0.0);

        // 44.1 kHz int16 mono and 16 kHz int32 stereo work cleanly.
        CHECK(r.configure({44100, 1, SampleFormat::Int16}));
        std::vector<int16_t> s44(4410);
        for (size_t i = 0; i < s44.size(); ++i) s44[i] = int16_t(12000 * std::sin(i * 2.0 * 3.141592653589793 * 500.0 / 44100.0));
        frames.clear();
        r.push(s44.data(), s44.size(), false, frames);
        CHECK(frames.size() >= 4 && rmsPcm(frames[2]) > 7000.0);

        CHECK(r.configure({16000, 2, SampleFormat::Int32}));
        std::vector<int32_t> s16(1600 * 2);
        for (size_t i = 0; i < 1600; ++i) {
            int32_t v = int32_t(1000000000.0 * std::sin(i * 2.0 * 3.141592653589793 * 400.0 / 16000.0));
            s16[2 * i] = v;
            s16[2 * i + 1] = v;
        }
        frames.clear();
        r.push(s16.data(), 1600, false, frames);
        CHECK(frames.size() >= 4 && rmsPcm(frames[2]) > 9000.0);
    }

    // 3. RenderResampler: upsamples 8 kHz PCM to 48 kHz stereo float32 & int16, bounds queue, pads silence.
    {
        RenderResampler ren;
        CHECK(!ren.configure({4000, 2, SampleFormat::Float32}));
        CHECK(ren.configure({48000, 2, SampleFormat::Float32}));
        Pcm pcm;
        pcm.fill(16384);
        ren.pushFrame(pcm, 100);
        std::vector<float> out(960 * 2, -1.0f);
        ren.pull(out.data(), 960);
        CHECK(std::fabs(out[20] - 0.5f) < 0.02f && std::fabs(out[21] - 0.5f) < 0.02f);
        // Pulling after queue empties yields silence.
        ren.pull(out.data(), 960);
        CHECK(rmsFloatStereo(out) == 0.0);
        // Queue stays bounded under excess pushes.
        for (int i = 0; i < 20; ++i) ren.pushFrame(pcm, 100);
        CHECK(ren.queuedSamples() <= Samples * 4);
    }

    // 3b. Device-paced playback: only frames the queue can fill are written (no silence padded
    //     mid-stream), the device is topped up to the 40 ms target, and a slipped clock resyncs.
    {
        RenderResampler ren;
        CHECK(ren.configure({48000, 2, SampleFormat::Float32}));
        CHECK(ren.readyFrames() == 0);
        Pcm pcm;
        pcm.fill(16384);
        for (int round = 0; round < 3; ++round) {
            ren.pushFrame(pcm, 100);
            const size_t ready = ren.readyFrames();
            CHECK(ready >= 900 && ready <= 966);
            std::vector<float> out(ready * 2, 0.0f);
            ren.pull(out.data(), ready);
            bool steady = true;
            for (float v : out) steady = steady && std::fabs(v - 0.5f) < 0.02f;
            CHECK(steady);
            CHECK(ren.readyFrames() == 0 && ren.queuedSamples() == 1);
        }
        CHECK(renderFramesNeeded(0, 0, 48000, RenderTargetMs) == 2);
        CHECK(renderFramesNeeded(480, 0, 48000, RenderTargetMs) == 2);    // 10 ms queued
        CHECK(renderFramesNeeded(960, 160, 48000, RenderTargetMs) == 0);  // 20 + 20 ms
        CHECK(renderFramesNeeded(0, 0, 48000, 1000) == 4);                 // capped per call
        CHECK(renderFramesNeeded(0, 0, 0, RenderTargetMs) == 0);
        CHECK(!renderClockSlipped(1000, 1040));
        CHECK(!renderClockSlipped(1000, 1000));
        CHECK(renderClockSlipped(1000, 950));   // device stalled: drop the backlog
        CHECK(renderClockSlipped(1000, 1200));  // rendered far ahead of time
    }

    // 4. Client protocol state machine: ATTACH/WELCOME clock sync, source IP/port check, PTT/VAD,
    //    mute/deafen, playback volume, attach timeout clearing mixer, detach, and redacted statsLine.
    {
        const uint32_t serverIp = 0x7f000001u;
        const uint16_t serverPort = 49100;
        ClientConfig cfg{10, 777, serverIp, serverPort, "secret-tok-123", Mode::PushToTalk, 100};
        Client cli(cfg);
        std::vector<Buffer> out;

        // Tick sends ATTACH.
        cli.tick(1000, out);
        CHECK(out.size() == 1 && !cli.attached());
        Packet sentAttach;
        CHECK(parse(out[0].data(), out[0].size(), sentAttach) && sentAttach.type == Type::Attach && sentAttach.token == "secret-tok-123");
        out.clear();

        // Capture before WELCOME does not send anything.
        Pcm loud;
        loud.fill(10000);
        CHECK(!cli.onCaptureFrame(loud, true, 1010, out) && out.empty());

        // Spoofed WELCOME from wrong IP or wrong port is rejected.
        Packet w;
        w.type = Type::Welcome; w.player = 10; w.session = 777; w.stamp = 50000; w.gain = RadiusCm;
        auto wb = encode(w);
        CHECK(!cli.onDatagram(0x0a000001u, serverPort, wb.data(), wb.size(), 1020));
        CHECK(!cli.onDatagram(serverIp, serverPort + 1, wb.data(), wb.size(), 1020));
        CHECK(!cli.attached() && cli.stats().remoteRejects == 2);

        // Real WELCOME at localNow=1020 (RTT=20ms -> midpoint 1010 -> offset = 50000 - 1010 = 48990).
        CHECK(cli.onDatagram(serverIp, serverPort, wb.data(), wb.size(), 1020));
        CHECK(cli.attached() && cli.haveClock() && cli.serverNow(1020) == 50010);

        // Capture with PTT pressed emits AUDIO on server clock; PTT released sends nothing; muted sends nothing.
        CHECK(cli.onCaptureFrame(loud, true, 1040, out) && out.size() == 1);
        Packet audioPkt;
        CHECK(parse(out[0].data(), out[0].size(), audioPkt) && audioPkt.type == Type::Audio && audioPkt.stamp == 50030 && audioPkt.sequence == 1);
        out.clear();
        CHECK(!cli.onCaptureFrame(loud, false, 1060, out) && out.empty());
        cli.setMuted(true);
        CHECK(!cli.onCaptureFrame(loud, true, 1080, out) && out.empty());
        cli.setMuted(false);

        // Incoming DELIVER from wrong endpoint is rejected; from server is queued and rendered with volume scaling.
        Packet d;
        d.type = Type::Deliver; d.player = 20; d.session = 777; d.stream = 888; d.stamp = 50030; d.sequence = 1; d.gain = FullGain;
        d.audio = compress(loud);
        auto db = encode(d);
        CHECK(!cli.onDatagram(0x0a000001u, serverPort, db.data(), db.size(), 1040));
        CHECK(cli.onDatagram(serverIp, serverPort, db.data(), db.size(), 1040));
        cli.setVolume(50);
        auto half = cli.renderFrame(1040 + JitterMs); // serverNow = 50030 + the jitter delay
        CHECK(std::abs(half[0] - 5000) < 300);

        // Deafened clears mixer and renders silence.
        d.sequence = 2; d.stamp = 50050; db = encode(d);
        CHECK(cli.onDatagram(serverIp, serverPort, db.data(), db.size(), 1060));
        cli.setDeafened(true);
        CHECK(rmsPcm(cli.renderFrame(1120)) == 0.0);
        cli.setDeafened(false);

        // Attach timeout clears attached state and mixer (stale audio never plays after outage).
        d.sequence = 3; d.stamp = 51500; db = encode(d);
        CHECK(cli.onDatagram(serverIp, serverPort, db.data(), db.size(), 2510));
        cli.tick(3000, out); // > 1500 ms since lastWelcome=1020
        CHECK(!cli.attached() && cli.stats().resets >= 1 && cli.stats().lastQueueDepth == 0);
        CHECK(!out.empty()); // re-sent ATTACH
        out.clear();

        // Re-attach, then switch mode to Off: emits DETACH and clears state.
        w.stamp = 52000; wb = encode(w);
        CHECK(cli.onDatagram(serverIp, serverPort, wb.data(), wb.size(), 3010) && cli.attached());
        cli.setMode(Mode::Off);
        cli.tick(3020, out);
        CHECK(!cli.attached() && out.size() == 1);
        Packet det;
        CHECK(parse(out[0].data(), out[0].size(), det) && det.type == Type::Detach);

        // Diagnostic statsLine must NEVER leak token or IP.
        auto line = cli.statsLine();
        CHECK(line.find("secret-tok-123") == std::string::npos && line.find("127.0.0.1") == std::string::npos);
        CHECK(line.find("sent=1") != std::string::npos && line.find("rej=") != std::string::npos);
    }

    return failures ? 1 : 0;
}
