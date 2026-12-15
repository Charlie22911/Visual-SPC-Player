#include "Spectrogram.h"
#include "AnalysisKernels.h"
#include "StereoBins.h"
#include "kiss_fftr.h"
#include "spectrum/spectrum.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <new>
namespace visual_spc {
struct Spectrogram::Impl {
    const AnalysisKernels& kernels = analysisKernels();
    unsigned fftSize, hopSize;
    std::vector<float> window, left, right, input, power, difference;
    std::vector<kiss_fft_cpx> output, leftOutput;
    kiss_fftr_cfg fft = nullptr;
    std::deque<SpectrumRow> rows;
    uint32_t generation = 0, discontinuity = 0;
    uint64_t nextFrame = 0;
    uint64_t segment = 0;
    RowSink sink = nullptr;
    void* sinkContext = nullptr;
    unsigned write = 0, available = 0, sinceRow = 0;
    float windowSum = 0;
    bool initialized = false, contiguous = false;
    Impl(unsigned size = FftSize, unsigned hop = HopSize,
        RowSink rowSink = nullptr, void* context = nullptr)
        : fftSize(size), hopSize(hop), window(size), left(size), right(size), input(size),
        power(size / 2 + 1), difference(size / 2 + 1),
        output(size / 2 + 1), leftOutput(size / 2 + 1), sink(rowSink), sinkContext(context) {
        fft = kiss_fftr_alloc(static_cast<int>(size), 0, nullptr, nullptr);
        if (!fft) throw std::bad_alloc();
        constexpr double pi = 3.14159265358979323846;
        for (unsigned i = 0; i < fftSize; ++i) {
            window[i] = static_cast<float>(0.5 - 0.5 * std::cos(2 * pi * i / fftSize));
            windowSum += window[i];
        }
    }
    ~Impl() { kiss_fftr_free(fft); }
    void clearInput() noexcept { write = available = sinceRow = 0; contiguous = false; }
    void transform(uint64_t frame) {
        for (unsigned channel = 0; channel < 2; ++channel) {
            const auto& samples = channel ? right : left;
            const unsigned tail = fftSize - write;
            kernels.window(input.data(), samples.data() + write, window.data(), tail);
            if (write) kernels.window(input.data() + tail, samples.data(), window.data() + tail, write);
            kiss_fftr(fft, input.data(), channel ? output.data() : leftOutput.data());
        }
        kernels.stereo({leftOutput.data(), output.data(), power.data(), difference.data(),
            fftSize / 2 + 1, windowSum});
        if (sink) {
            sink(sinkContext, {generation, frame, segment, power, difference});
        } else {
            // The reference/history adapter alone retains rows. Pop first so
            // the container never exceeds the published bound.
            while (!rows.empty() && (rows.size() >= SampleRate * 10 / hopSize ||
                frame - rows.front().nativeFrame >= SampleRate * 10))
                rows.pop_front();
            rows.push_back({generation, frame, power, difference});
        }
    }
};
Spectrogram::Spectrogram() : impl_(std::make_unique<Impl>()) {}
Spectrogram::Spectrogram(RowSink sink, void* context)
    : impl_(std::make_unique<Impl>(FftSize, HopSize, sink, context)) {}
Spectrogram::~Spectrogram() = default;
bool Spectrogram::configure(unsigned fftSize, unsigned hopSize) {
    if (!spc_spectrum_valid_config(fftSize, hopSize)) return false;
    if (impl_->fftSize == fftSize && impl_->hopSize == hopSize) return true;
    auto replacement = std::make_unique<Impl>(fftSize, hopSize, impl_->sink, impl_->sinkContext);
    replacement->generation = impl_->generation;
    replacement->initialized = impl_->initialized;
    replacement->segment = impl_->segment;
    impl_ = std::move(replacement);
    return true;
}
unsigned Spectrogram::fftSize() const noexcept { return impl_->fftSize; }
unsigned Spectrogram::hopSize() const noexcept { return impl_->hopSize; }
unsigned Spectrogram::binCount() const noexcept { return impl_->fftSize / 2 + 1; }
void Spectrogram::reset(uint32_t generation) {
    impl_->rows.clear(); impl_->clearInput();
    impl_->generation = generation; impl_->initialized = true;
    ++impl_->segment;
}
const std::deque<SpectrumRow>& Spectrogram::rows() const noexcept { return impl_->rows; }
bool Spectrogram::ingest(const SpectrumPacket& packet) {
    auto& state = *impl_;
    if (!packet.frameCount || packet.frameCount > 512 ||
        packet.nativeFrame > std::numeric_limits<uint64_t>::max() - packet.frameCount ||
        (state.initialized && packet.generation < state.generation)) return false;
    if (!state.initialized || packet.generation != state.generation) reset(packet.generation);
    if (!state.contiguous || state.nextFrame != packet.nativeFrame || state.discontinuity != packet.discontinuity) {
        // A backwards frame within one generation starts a new timeline.
        if (state.contiguous && packet.nativeFrame < state.nextFrame) state.rows.clear();
        if (state.contiguous) ++state.segment;
        state.clearInput();
        state.discontinuity = packet.discontinuity;
    }
    state.contiguous = true;
    for (unsigned i = 0; i < packet.frameCount; ++i) {
        state.left[state.write] = packet.pcm[i * 2] / 32768.0f;
        state.right[state.write] = packet.pcm[i * 2 + 1] / 32768.0f;
        state.write = (state.write + 1) % state.fftSize;
        if (state.available < state.fftSize) {
            if (++state.available == state.fftSize) { state.transform(packet.nativeFrame + i + 1); state.sinceRow = 0; }
        } else if (++state.sinceRow == state.hopSize) {
            state.transform(packet.nativeFrame + i + 1); state.sinceRow = 0;
        }
    }
    state.nextFrame = packet.nativeFrame + packet.frameCount;
    return true;
}
}
