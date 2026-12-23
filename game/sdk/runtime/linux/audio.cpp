// LOCAL (ETM): audio/xaudio2.cpp for Linux: the mixer's output through SDL (PipeWire, PulseAudio or ALSA)
#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <future>
#include <string>
#include <thread>
#include <vector>

#include "audio/audio.h"
#include "core/log.h"

namespace audio {

namespace {

// the console's stereo downmix in the DOLBY image: centre and back pair at -3 dB, no sub
constexpr float kCentreFold = 0.707f;
constexpr float kBackFold = 0.707f;

std::atomic<bool> g_surround{false};
std::atomic<bool> g_mono{false};
std::atomic<uint32_t> g_mode{kOutputAuto};
std::atomic<bool> g_mode_changed{false};
std::atomic<uint32_t> g_vol_master{100}, g_vol_effects{100}, g_vol_streams{100};
std::atomic<uint32_t> g_starved{0}, g_stalls{0}, g_reopens{0}, g_limited{0};
std::atomic<float> g_peak{0};
std::atomic<uint64_t> g_frames{0};

constexpr uint32_t kFrames = kRate / 100;  // 10 ms
constexpr uint32_t kRetryBlocks = 100;     // a second between tries to open a device

uint32_t EnvPercent(const char* name, uint32_t v) {
    const char* e = std::getenv(name);
    return e ? std::min<uint32_t>(uint32_t(std::max(0, std::atoi(e))), 200) : v;
}

// ETM_AUDIO_DEVICE=text picks the device whose name contains text (default: the system's, followed when it changes)
SDL_AudioDeviceID FindDevice() {
    const char* want = std::getenv("ETM_AUDIO_DEVICE");
    if (!want || !*want) return SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK;
    auto lower = [](std::string s) {
        for (char& c : s) c = char(std::tolower(uint8_t(c)));
        return s;
    };
    SDL_AudioDeviceID found = SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK;
    int n = 0;
    SDL_AudioDeviceID* list = SDL_GetAudioPlaybackDevices(&n);
    for (int i = 0; list && i < n; i++) {
        const char* name = SDL_GetAudioDeviceName(list[i]);
        LOGR("audio: device %d: %s", i, name ? name : "?");
        if (name && found == SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK && lower(name).find(lower(want)) != std::string::npos) found = list[i];
    }
    SDL_free(list);
    if (found == SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK) LOGR("audio: ETM_AUDIO_DEVICE '%s' not found, using the default", want);
    return found;
}

struct Output {
    SDL_AudioDeviceID device = 0;
    SDL_AudioStream* stream = nullptr;
    int device_channels = 0;
    int device_frames = 0;  // what it takes at once, at its own rate
    int channels = 0;       // what the stream is given: all six bins, or the stereo fold

    explicit operator bool() const { return stream != nullptr; }
};

void Close(Output& out) {
    if (out.stream) SDL_DestroyAudioStream(out.stream);
    if (out.device) SDL_CloseAudioDevice(out.device);
    out = Output{};
}

SDL_AudioSpec SourceSpec(int channels) { return {SDL_AUDIO_F32, channels, int(kRate)}; }

// what the player hears by the setting and the device's speakers; false when the device's format cannot be read
bool Fit(Output& out) {
    SDL_AudioSpec spec{};
    if (!SDL_GetAudioDeviceFormat(out.device, &spec, &out.device_frames)) return false;
    out.device_channels = spec.channels;
    const uint32_t mode = g_mode;
    const bool speakers = spec.channels >= int(kChannels);
    g_surround = mode == kOutputSurround || (mode == kOutputAuto && speakers);
    g_mono = mode == kOutputMono;
    out.channels = g_surround && speakers ? int(kChannels) : 2;
    if (out.stream) {
        const SDL_AudioSpec source = SourceSpec(out.channels);
        SDL_SetAudioStreamFormat(out.stream, &source, nullptr);
    }
    LOGR("audio: %s output through %s, %d device channels", g_mono ? "mono" : g_surround ? "5.1" : "stereo",
         SDL_GetCurrentAudioDriver(), spec.channels);
    return true;
}

Output Open() {
    Output out;
    static bool started = false;
    if (!started && !(started = SDL_InitSubSystem(SDL_INIT_AUDIO))) return out;
    out.device = SDL_OpenAudioDevice(FindDevice(), nullptr);
    if (!out.device) return out;
    if (Fit(out)) {
        SDL_AudioSpec device{};
        SDL_GetAudioDeviceFormat(out.device, &device, nullptr);
        const SDL_AudioSpec source = SourceSpec(out.channels);
        out.stream = SDL_CreateAudioStream(&source, &device);
    }
    if (!out.stream || !SDL_BindAudioStream(out.device, out.stream)) Close(out);
    return out;
}

// with no device the mix still runs at its rate, so the title's sounds play out and end
void RenderUnheard(const std::function<void(float*, uint32_t)>& render) {
    std::vector<float> buf(kFrames * kChannels);
    auto start = std::chrono::steady_clock::now();
    for (uint32_t done = 0; done < kRetryBlocks;) {
        auto due = std::chrono::steady_clock::now() - start;
        for (; done < kRetryBlocks && done * std::chrono::milliseconds(10) < due; done++) render(buf.data(), kFrames);
        SDL_Delay(2);
    }
}

// samples over 0.9 are folded smoothly towards 1, so a loud mix never hard clips
void Limit(std::vector<float>& block) {
    float peak = 0;
    bool over = false;
    for (float& v : block) {
        float a = std::fabs(v);
        if (!(a <= 1e6f)) {  // NaN or absurd
            v = 0;
            continue;
        }
        peak = std::max(peak, a);
        if (a > 0.9f) {
            over = true;
            float y = 0.9f + 0.1f * std::tanh((a - 0.9f) / 0.1f);
            v = v < 0 ? -y : y;
        }
    }
    if (over) g_limited++;
    float old = g_peak.load();
    while (peak > old && !g_peak.compare_exchange_weak(old, peak)) {}
}

// the stereo fold, or its average on both for mono, in place
void Fold(std::vector<float>& block, bool mono) {
    for (uint32_t i = 0; i < kFrames; i++) {
        const float* s = &block[i * kChannels];
        float left = s[0] + kCentreFold * s[2] + kBackFold * s[4];
        float right = s[1] + kCentreFold * s[2] + kBackFold * s[5];
        if (mono) left = right = (left + right) * 0.5f;
        block[i * 2] = left;
        block[i * 2 + 1] = right;
    }
}

void Pump(Output& out, const std::function<void(float*, uint32_t)>& render) {
    const bool mute = std::getenv("XBE_MUTE") != nullptr;
    constexpr uint32_t kMaxQueued = 10;
    uint32_t depth = 3;
    std::vector<float> block(kFrames * kChannels);
    auto submitted = std::chrono::steady_clock::now();
    auto checked = submitted;
    uint32_t last_master = 1000;
    for (bool first = true;; first = false) {
        const auto now = std::chrono::steady_clock::now();
        // the default device can change under the stream (headset plugged in)
        if (now - checked > std::chrono::seconds(2)) {
            checked = now;
            SDL_AudioSpec spec{};
            if (!SDL_GetAudioDeviceFormat(out.device, &spec, nullptr)) return;
            if (spec.channels != out.device_channels && !Fit(out)) return;
        }
        if (uint32_t vm = g_vol_master; vm != last_master) {
            last_master = vm;
            SDL_SetAudioStreamGain(out.stream, mute ? 0.0f : float(vm) / 100.0f);
        }
        if (g_mode_changed.exchange(false) && !Fit(out)) return;
        const int bytes = SDL_GetAudioStreamQueued(out.stream);
        if (bytes < 0) return;
        const uint32_t block_bytes = kFrames * uint32_t(out.channels) * sizeof(float);
        const uint32_t queued = (uint32_t(bytes) + block_bytes - 1) / block_bytes;
        // enough for what the device takes at once, and a block more each time it ran dry
        const uint32_t floor = uint32_t(std::max(out.device_frames, 0)) / kFrames + 2;
        if (!first && !queued && depth < kMaxQueued) {
            depth++;
            g_starved++;
            LOGI("audio: output starved, queueing %u ms", std::max(depth, floor) * 10);
        }
        if (queued >= std::max(depth, floor)) {
            if (now - submitted > std::chrono::seconds(2)) {
                g_stalls++;
                LOGR("audio: output stalled, %u blocks not taken for 2 s", queued);
                return;
            }
            SDL_Delay(2);
            continue;
        }
        render(block.data(), kFrames);
        if (out.channels == 2) {
            Fold(block, g_mono);
            std::fill(block.begin() + kFrames * 2, block.end(), 0.0f);
        }
        Limit(block);
        g_frames += kFrames;
        if (!SDL_PutAudioStreamData(out.stream, block.data(), int(block_bytes))) {
            LOGR("audio: submit failed: %s", SDL_GetError());
            return;
        }
        submitted = std::chrono::steady_clock::now();
    }
}

}  // namespace

bool IsSurround() { return g_surround; }
bool IsMono() { return g_mono; }

void SetVolumes(uint32_t master, uint32_t effects, uint32_t streams) {
    g_vol_master = EnvPercent("ETM_VOL_MASTER", std::min(master, 200u));
    g_vol_effects = EnvPercent("ETM_VOL_EFFECTS", std::min(effects, 200u));
    g_vol_streams = EnvPercent("ETM_VOL_STREAMS", std::min(streams, 200u));
}
float EffectsGain() { return float(g_vol_effects) / 100.0f; }
float StreamsGain() { return float(g_vol_streams) / 100.0f; }
Stats TakeStats() {
    Stats s;
    s.starved = g_starved.exchange(0);
    s.stalls = g_stalls.exchange(0);
    s.reopens = g_reopens.exchange(0);
    s.limited_blocks = g_limited.exchange(0);
    s.peak = g_peak.exchange(0);
    return s;
}
uint64_t FramesSubmitted() { return g_frames; }

void SetOutputMode(uint32_t mode) {
    if (g_mode.exchange(mode) != mode) g_mode_changed = true;
}

void StartOutput(std::function<void(float*, uint32_t)> render) {
    std::promise<void> opened;
    std::future<void> known = opened.get_future();
    std::thread([render, opened = std::move(opened)]() mutable {
        Output out = Open();
        if (!out) LOGE("audio: no output, no sound (%s)", SDL_GetError());
        opened.set_value();
        for (;;) {
            if (out) {
                Pump(out, render);
                Close(out);
                g_reopens++;
                LOGR("audio: output device lost, reopening");
            } else {
                RenderUnheard(render);
            }
            out = Open();
        }
    }).detach();
    known.wait();
}

}  // namespace audio
