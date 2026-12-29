// SPDX-License-Identifier: BSD-3-Clause
#include "clip_guard.h"
#include "devices.h"
#include "serial_worker.h"
#include "dsp.h"
#include "log.h"
#include "pulse_api.h"
#include "sink.h"
#include "subprocess.h"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#endif

#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_ENGINE
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#include "miniaudio.h"

namespace zcall::audio {

namespace {

constexpr ma_uint32 kSampleRate = 16000;
constexpr ma_uint32 kChannels = 1;
constexpr size_t kMaxRingSamples = kSampleRate * 2;

struct RingBuffer {
    std::mutex lock;
    std::condition_variable cv;
    std::deque<int16_t> samples;
    bool closed{false};

    void push(const int16_t* data, size_t count) {
        std::lock_guard<std::mutex> guard(lock);
        if (closed) return;
        for (size_t i = 0; i < count; ++i) {
            if (samples.size() >= kMaxRingSamples) samples.pop_front();
            samples.push_back(data[i]);
        }
        cv.notify_one();
    }

    bool popFrame(int16_t* out, size_t count, int timeoutMs) {
        std::unique_lock<std::mutex> guard(lock);
        const bool ready = cv.wait_for(guard, std::chrono::milliseconds(timeoutMs), [&] {
            return closed || samples.size() >= count;
        });
        if (!ready || samples.size() < count) return false;
        for (size_t i = 0; i < count; ++i) {
            out[i] = samples.front();
            samples.pop_front();
        }
        return true;
    }

    size_t popAvailable(int16_t* out, size_t count) {
        std::lock_guard<std::mutex> guard(lock);
        const size_t n = std::min(count, samples.size());
        for (size_t i = 0; i < n; ++i) {
            out[i] = samples.front();
            samples.pop_front();
        }
        if (n < count) std::memset(out + n, 0, (count - n) * sizeof(int16_t));
        return n;
    }

    size_t size() {
        std::lock_guard<std::mutex> guard(lock);
        return samples.size();
    }

    void close() {
        std::lock_guard<std::mutex> guard(lock);
        closed = true;
        cv.notify_all();
    }

    void reset() {
        std::lock_guard<std::mutex> guard(lock);
        samples.clear();
        closed = false;
    }
};

struct MaDeviceState {
    ma_device device{};
    bool initialized{false};
    RingBuffer ring;
};

void captureCallback(ma_device* device, void*, const void* input, ma_uint32 frameCount) {
    auto* state = static_cast<MaDeviceState*>(device->pUserData);
    if (!state || !input || frameCount == 0) return;
    state->ring.push(static_cast<const int16_t*>(input), size_t(frameCount));
}

void playbackCallback(ma_device* device, void* output, const void*, ma_uint32 frameCount) {
    auto* state = static_cast<MaDeviceState*>(device->pUserData);
    auto* dst = static_cast<int16_t*>(output);
    if (!dst || frameCount == 0) return;
    if (!state) {
        std::memset(dst, 0, size_t(frameCount) * sizeof(int16_t));
        return;
    }
    state->ring.popAvailable(dst, size_t(frameCount));
}

void destroyMaState(MaDeviceState* state) {
    if (!state) return;
    state->ring.close();
    if (state->initialized) {
        ma_device_uninit(&state->device);
        state->initialized = false;
    }
    delete state;
}

std::string deviceError(const char* prefix, ma_result rc) {
    return std::string(prefix) + " (" + std::to_string(int(rc)) + ")";
}

void writeWavHeader(std::FILE* file, uint32_t dataBytes) {
    const uint32_t byteRate = kSampleRate * kChannels * 2;
    const uint16_t blockAlign = kChannels * 2;
    const uint16_t bits = 16;
    const uint16_t pcm = 1;
    const uint16_t ch = kChannels;
    const uint32_t sr = kSampleRate;
    const uint32_t fmtSize = 16;
    const uint32_t riffSize = 36 + dataBytes;
    std::fwrite("RIFF", 1, 4, file);
    std::fwrite(&riffSize, 4, 1, file);
    std::fwrite("WAVEfmt ", 1, 8, file);
    std::fwrite(&fmtSize, 4, 1, file);
    std::fwrite(&pcm, 2, 1, file);
    std::fwrite(&ch, 2, 1, file);
    std::fwrite(&sr, 4, 1, file);
    std::fwrite(&byteRate, 4, 1, file);
    std::fwrite(&blockAlign, 2, 1, file);
    std::fwrite(&bits, 2, 1, file);
    std::fwrite("data", 1, 4, file);
    std::fwrite(&dataBytes, 4, 1, file);
}

bool endsWithWav(const std::string& path) {
    if (path.size() < 4) return false;
    const std::string tail = path.substr(path.size() - 4);
    return tail == ".wav" || tail == ".WAV";
}

class NullVolumeControl final : public VolumeControl {
public:
    bool available() override { return false; }
    std::optional<std::string> getVolume(const std::string&) override { return std::nullopt; }
    void setVolume(const std::string&, int64_t) override {}
};

}

std::optional<std::string> which(const std::string&) { return std::nullopt; }

std::vector<std::string> hostEnvironment(char**, bool) { return {}; }

RunResult run(const std::vector<std::string>&, int, bool) {
    RunResult r;
    r.error = "unsupported";
    return r;
}

std::unique_ptr<Process> Process::spawn(const std::vector<std::string>&, const Options&, std::string* error) {
    if (error) *error = "subprocess unavailable";
    return nullptr;
}

Process::~Process() = default;
bool Process::running() { return false; }
void Process::closeStdin() {}
void Process::terminate() {}
void Process::kill() {}
bool Process::wait(int) { return true; }
void Process::stop(int) {}

bool readExact(int fd, void* buffer, size_t n) {
#if defined(__unix__) || defined(__APPLE__)
    auto* p = static_cast<uint8_t*>(buffer);
    while (n > 0) {
        const ssize_t r = ::read(fd, p, n);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return false;
        p += r;
        n -= static_cast<size_t>(r);
    }
    return true;
#else
    (void)fd;
    (void)buffer;
    (void)n;
    return false;
#endif
}

bool writeAll(int fd, const void* data, size_t n) {
#if defined(__unix__) || defined(__APPLE__)
    const auto* p = static_cast<const uint8_t*>(data);
    while (n > 0) {
        const ssize_t w = ::write(fd, p, n);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) return false;
        p += w;
        n -= static_cast<size_t>(w);
    }
    return true;
#else
    (void)fd;
    (void)data;
    (void)n;
    return false;
#endif
}

std::shared_ptr<PulseSimpleApi> PulseSimpleApi::load(std::string* error) {
    if (error) *error = "miniaudio backend";
    return nullptr;
}

bool PulseApi::available() { return false; }
bool PulseApi::isRunning() { return false; }
std::optional<std::string> PulseApi::defaultSource() { return std::nullopt; }
std::vector<std::string> PulseApi::listNames(bool) { return {}; }
bool PulseApi::hasSourceAndSink(const std::string&, const std::string&) { return false; }
std::optional<int> PulseApi::getSourceVolumePercent(const std::string&) { return std::nullopt; }
bool PulseApi::setSourceVolumeRaw(const std::string&, uint32_t) { return false; }

std::optional<int> parseVolumePercent(const std::string&) { return std::nullopt; }
std::optional<double> parseVolumeDb(const std::string&) { return std::nullopt; }
int64_t rawFromDb(double db) { return static_cast<int64_t>(std::llround(65536.0 * std::pow(10.0, db / 60.0))); }
int64_t rawFromPercent(int pct) { return static_cast<int64_t>(std::llround(65536.0 * std::clamp(pct, 0, 150) / 100.0)); }
std::string pyFloat(double v) { return fmt("%.1f", v); }

std::shared_ptr<VolumeControl> pactlVolumeControl() { return std::make_shared<NullVolumeControl>(); }

ClipGuard::ClipGuard(std::optional<std::string> source, std::shared_ptr<VolumeControl> control, bool async)
    : m_async(async), m_state(std::make_shared<State>()) {
    m_state->source = std::move(source);
    m_state->control = std::move(control);
}

ClipGuard::~ClipGuard() {
    m_state->dead.store(true);
}

void ClipGuard::setSource(std::optional<std::string> source) {
    std::lock_guard<std::mutex> lock(m_state->sourceLock);
    m_state->source = std::move(source);
}

void ClipGuard::setPercent(int) {}
void ClipGuard::setAutoGain(bool wantAuto) { m_state->manual.store(!wantAuto); }
void ClipGuard::feed(const int16_t*, size_t) {}
std::string ClipGuard::report() { return "mic guard off"; }
void ClipGuard::announce() {}
void ClipGuard::announceMode() const {}

std::optional<std::string> ClipGuard::source() const {
    std::lock_guard<std::mutex> lock(m_state->sourceLock);
    return m_state->source;
}

bool pulseRunning() { return true; }
std::vector<std::string> pulseNames(const std::string&) { return {}; }
std::vector<std::string> parsePulseNames(const std::string&) { return {}; }
MaybeName present(const MaybeName& name, const std::string&) { return name; }
MaybeName pulseMic() { return std::nullopt; }
MaybeName defaultSource() { return std::nullopt; }
std::vector<std::string> micCommand(const MaybeName&, const MaybeName&) { return {}; }
std::string ecConfig(const std::string&, const MaybeName&, const MaybeName&, bool, bool, bool) { return {}; }
std::vector<LoopThread> pipewireLoops() { return {}; }
std::optional<int> schedPolicy(int, int) { return std::nullopt; }
std::optional<int> parseSchedPolicy(const std::string&) { return std::nullopt; }
std::string rtSummary() { return "miniaudio"; }
void pipewireRealtime() {}

Mic::Mic(MaybeName device, MaybeName source) : m_device(std::move(device)), m_source(std::move(source)) {
    auto* state = new MaDeviceState();
    ma_device_config config = ma_device_config_init(ma_device_type_capture);
    config.capture.format = ma_format_s16;
    config.capture.channels = kChannels;
    config.sampleRate = kSampleRate;
    config.dataCallback = captureCallback;
    config.pUserData = state;
    if (ma_device_init(nullptr, &config, &state->device) == MA_SUCCESS) {
        state->initialized = true;
        if (ma_device_start(&state->device) == MA_SUCCESS) {
            m_pulseStream = state;
            return;
        }
    }
    destroyMaState(state);
}

Mic::~Mic() { close(); }

void Mic::switchTo(const MaybeName& source) {
    std::lock_guard<std::mutex> lock(m_lock);
    m_source = source;
}

void Mic::close() {
    MaDeviceState* state = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_lock);
        m_closed = true;
        state = static_cast<MaDeviceState*>(m_pulseStream);
        m_pulseStream = nullptr;
    }
    destroyMaState(state);
}

bool Mic::closed() {
    std::lock_guard<std::mutex> lock(m_lock);
    return m_closed;
}

void Mic::recover() {
    std::lock_guard<std::mutex> lock(m_lock);
    if (m_closed || m_pulseStream) return;
    auto* state = new MaDeviceState();
    ma_device_config config = ma_device_config_init(ma_device_type_capture);
    config.capture.format = ma_format_s16;
    config.capture.channels = kChannels;
    config.sampleRate = kSampleRate;
    config.dataCallback = captureCallback;
    config.pUserData = state;
    if (ma_device_init(nullptr, &config, &state->device) == MA_SUCCESS) {
        state->initialized = true;
        if (ma_device_start(&state->device) == MA_SUCCESS) {
            m_pulseStream = state;
            return;
        }
    }
    destroyMaState(state);
}

bool Mic::nextFrame(int16_t* out) {
    MaDeviceState* state = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_lock);
        if (m_closed) return false;
        state = static_cast<MaDeviceState*>(m_pulseStream);
    }
    if (!state) return false;
    if (!state->ring.popFrame(out, static_cast<size_t>(kFrame), 100)) return false;
    const double now = monoSeconds();
    if (m_lastFrame >= 0) {
        const double gap = now - m_lastFrame;
        double prev = gapMax.load();
        while (gap > prev && !gapMax.compare_exchange_weak(prev, gap)) {}
        if (gap >= 0.08) gaps.fetch_add(1);
    }
    m_lastFrame = now;
    frames.fetch_add(1);
    return true;
}

Processing::Processing(bool highPass, bool noiseSuppression, bool voiceDetection)
    : m_highPass(highPass), m_noiseSuppression(noiseSuppression), m_voiceDetection(voiceDetection) {}

Processing::~Processing() { stop(); }

bool Processing::start(const MaybeName&, const MaybeName&) { return false; }

void Processing::stop() {}

bool Processing::setNoiseSuppression(bool on) {
    m_noiseSuppression = on;
    return false;
}

std::unique_ptr<PulseOut> PulseOut::open(const std::optional<std::string>& device, std::string* error) {
    std::unique_ptr<PulseOut> out(new PulseOut());
    out->m_stream = out->openStream(device, error);
    if (!out->m_stream) return nullptr;
    return out;
}

PulseOut::~PulseOut() { close(); }

void* PulseOut::openStream(const std::optional<std::string>&, std::string* error) {
    auto* state = new MaDeviceState();
    ma_device_config config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = ma_format_s16;
    config.playback.channels = kChannels;
    config.sampleRate = kSampleRate;
    config.dataCallback = playbackCallback;
    config.pUserData = state;
    const ma_result initRc = ma_device_init(nullptr, &config, &state->device);
    if (initRc != MA_SUCCESS) {
        if (error) *error = deviceError("miniaudio playback init failed", initRc);
        destroyMaState(state);
        return nullptr;
    }
    state->initialized = true;
    const ma_result startRc = ma_device_start(&state->device);
    if (startRc != MA_SUCCESS) {
        if (error) *error = deviceError("miniaudio playback start failed", startRc);
        destroyMaState(state);
        return nullptr;
    }
    return state;
}

bool PulseOut::write(const int16_t* pcm, int samples, std::string* error) {
    std::lock_guard<std::mutex> lock(m_lock);
    auto* state = static_cast<MaDeviceState*>(m_stream);
    if (!state || m_failed) {
        if (error) *error = "miniaudio playback closed";
        return false;
    }
    if (silent.load()) {
        if (m_zero.size() < size_t(samples)) m_zero.assign(size_t(samples), 0);
        state->ring.push(m_zero.data(), size_t(samples));
    } else {
        state->ring.push(pcm, size_t(samples));
    }
    return true;
}

void PulseOut::close() {
    MaDeviceState* state = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_lock);
        state = static_cast<MaDeviceState*>(m_stream);
        m_stream = nullptr;
        m_failed = true;
    }
    destroyMaState(state);
}

std::optional<double> PulseOut::latencyMs() {
    std::lock_guard<std::mutex> lock(m_lock);
    auto* state = static_cast<MaDeviceState*>(m_stream);
    if (!state) return std::nullopt;
    return (1000.0 * double(state->ring.size())) / double(kSampleRate);
}

bool PulseOut::switchTo(const std::optional<std::string>& device, std::string* error) {
    void* replacement = openStream(device, error);
    if (!replacement) return false;
    MaDeviceState* old = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_lock);
        old = static_cast<MaDeviceState*>(m_stream);
        m_stream = replacement;
        m_failed = false;
    }
    destroyMaState(old);
    return true;
}

std::unique_ptr<PipeSink> PipeSink::start(const std::vector<std::string>&, std::string* error) {
    if (error) *error = "pipe sink unavailable";
    return nullptr;
}

bool PipeSink::write(const int16_t*, int, std::string* error) {
    if (error) *error = "pipe sink unavailable";
    return false;
}

void PipeSink::close() {}
void PipeSink::abort() {}

bool PipeSink::replace(const std::vector<std::string>&, std::string* error) {
    if (error) *error = "pipe sink unavailable";
    return false;
}

std::unique_ptr<FileSink> FileSink::open(const std::string& path, std::string* error) {
    std::FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) {
        if (error) *error = "open failed: " + path;
        return nullptr;
    }
    std::unique_ptr<FileSink> out(new FileSink());
    out->m_file = file;
    out->m_wav = endsWithWav(path);
    if (out->m_wav) writeWavHeader(file, 0);
    return out;
}

FileSink::~FileSink() { close(); }

bool FileSink::write(const int16_t* pcm, int samples, std::string* error) {
    if (!m_file) {
        if (error) *error = "file closed";
        return false;
    }
    const int16_t* src = pcm;
    if (silent.load()) {
        if (m_zero.size() < size_t(samples)) m_zero.assign(size_t(samples), 0);
        src = m_zero.data();
    }
    const size_t n = static_cast<size_t>(samples);
    if (std::fwrite(src, sizeof(int16_t), n, m_file) != n) {
        if (error) *error = "write failed";
        return false;
    }
    m_bytes += static_cast<uint32_t>(n * sizeof(int16_t));
    return true;
}

void FileSink::close() {
    if (!m_file) return;
    if (m_wav) {
        std::fseek(m_file, 0, SEEK_SET);
        writeWavHeader(m_file, m_bytes);
    }
    std::fclose(m_file);
    m_file = nullptr;
}

std::vector<std::string> speakerCommand(const std::optional<std::string>&) { return {}; }
std::vector<std::string> fallbackPlayerCommand(const std::optional<std::string>&, bool) { return {}; }

}
