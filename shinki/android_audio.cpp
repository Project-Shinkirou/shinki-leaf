// The standalone core is loaded in the Manager process without an SDLActivity.
#include "sdl_audio.hpp"
#include <aaudio/AAudio.h>
#include <algorithm>
#include <atomic>
#include <span>

namespace wa2::platform {
struct SdlAudio::Impl {
    explicit Impl(audio::Mixer& mixer) : mixer(mixer) {}
    audio::Mixer& mixer;
    AAudioStream* stream{};
    unsigned rate{}, burst{};
    std::atomic<bool> paused{};
    std::atomic<uint64_t> calls{}, frames{}, errors{};
    std::atomic<aaudio_result_t> stream_error{AAUDIO_OK};
    std::string error;

    static aaudio_data_callback_result_t fill(AAudioStream*, void* user, void* buffer, int32_t count) noexcept {
        auto& self = *static_cast<Impl*>(user);
        if (count <= 0) return AAUDIO_CALLBACK_RESULT_CONTINUE;
        std::span samples(static_cast<float*>(buffer), static_cast<size_t>(count) * 2);
        if (self.paused.load(std::memory_order_relaxed)) {
            std::fill(samples.begin(), samples.end(), 0.0f);
        } else {
            try {
                self.mixer.render(samples, self.rate);
                self.frames += count;
            } catch (...) {
                std::fill(samples.begin(), samples.end(), 0.0f);
                ++self.errors;
            }
        }
        ++self.calls;
        return AAUDIO_CALLBACK_RESULT_CONTINUE;
    }
    static void failure(AAudioStream*, void* user, aaudio_result_t error) noexcept {
        auto& self = *static_cast<Impl*>(user);
        self.stream_error.store(error);
        ++self.errors;
    }
};

SdlAudio::SdlAudio(audio::Mixer& mixer) : impl_(std::make_unique<Impl>(mixer)) {}
SdlAudio::~SdlAudio() { close(); }

bool SdlAudio::open(const std::string& requested) {
    close();
    auto& s = *impl_;
    s.error.clear();
    s.stream_error = AAUDIO_OK;
    if (!requested.empty()) { s.error = "Only the default Android output is available"; return false; }
    AAudioStreamBuilder* builder{};
    auto result = AAudio_createStreamBuilder(&builder);
    if (result == AAUDIO_OK) {
        AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
        AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
        AAudioStreamBuilder_setChannelCount(builder, 2);
        AAudioStreamBuilder_setUsage(builder, AAUDIO_USAGE_GAME);
        AAudioStreamBuilder_setDataCallback(builder, Impl::fill, &s);
        AAudioStreamBuilder_setErrorCallback(builder, Impl::failure, &s);
        result = AAudioStreamBuilder_openStream(builder, &s.stream);
        AAudioStreamBuilder_delete(builder);
    }
    if (result == AAUDIO_OK) {
        s.rate = AAudioStream_getSampleRate(s.stream);
        s.burst = AAudioStream_getFramesPerBurst(s.stream);
        result = AAudioStream_requestStart(s.stream);
    }
    if (result == AAUDIO_OK) return true;
    s.error = AAudio_convertResultToText(result);
    close();
    return false;
}
void SdlAudio::close() {
    if (impl_->stream) {
        AAudioStream_requestStop(impl_->stream);
        AAudioStream_close(impl_->stream);
        impl_->stream = nullptr;
    }
}
void SdlAudio::pause(bool paused) { impl_->paused.store(paused); }
std::vector<std::string> SdlAudio::devices() { return {}; }
AudioStatus SdlAudio::status() const {
    const auto& s = *impl_;
    const auto result = s.stream_error.load();
    return {s.rate, s.burst, s.calls.load(), s.frames.load(), s.errors.load(), "AAudio",
            result == AAUDIO_OK ? s.error : AAudio_convertResultToText(result)};
}
}
