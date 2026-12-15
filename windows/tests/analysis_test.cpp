#include "model/AnalysisKernels.h"
#include "model/StereoBins.h"
#include "model/Metrics.h"
#include "test_check.h"
#include <random>
#include <string_view>
using namespace visual_spc;

int main() {
    auto record = std::make_unique<HistoryRecord>(), previous = std::make_unique<HistoryRecord>();
    auto voices = std::make_unique<VoiceMasks>();
    std::mt19937 rng(177);
    for (unsigned a = 0; a < record->ram.size(); ++a) {
        record->ram[a] = static_cast<uint8_t>(rng());
        previous->ram[a] = a % 3 == 0 ? record->ram[a] : static_cast<uint8_t>(rng());
        if (a % 11 == 0) (*voices)[a] = static_cast<uint16_t>(rng() & 511);
    }
    for (auto& byte : record->access) byte = static_cast<uint8_t>(rng() & rng() & rng() & rng());
    const auto& active = analysisKernels();
    const auto& baseline = baselineKernels();
    std::printf("Testing %s against baseline\n", analysisBackendName());
    CHECK(std::string_view(analysisBackendName()) == active.name);
    // Include DC, Nyquist, and incomplete eight-bin groups. Match the
    // two-channel operation order even when the values nearly cancel.
    std::array<kiss_fft_cpx, 129> left, right;
    std::array<float, 129> power{}, difference{}, samples, window, input{};
    std::uniform_real_distribution<float> sample(-1024.0f, 1024.0f);
    for (unsigned i = 0; i < left.size(); ++i) {
        left[i] = {sample(rng), sample(rng)};
        right[i] = i % 3 ? kiss_fft_cpx{sample(rng), sample(rng)} : left[i];
        samples[i] = sample(rng); window[i] = sample(rng);
    }
    for (const auto* kernels : {&baseline, &active}) {
        for (unsigned n = 2; n <= left.size(); ++n) {
            constexpr float gain = 511.96875f;
            power.fill(-1); difference.fill(-1); input.fill(-1);
            kernels->window(input.data(), samples.data(), window.data(), n);
            kernels->stereo({left.data(), right.data(), power.data(), difference.data(), n, gain});
            for (unsigned i = 0; i < n; ++i) {
                CHECK(input[i] == samples[i] * window[i]);
                const float scale = (i == 0 || i + 1 == n ? 1.0f : 2.0f) / gain;
                const float lr = left[i].r * scale, li = left[i].i * scale;
                const float rr = right[i].r * scale, ri = right[i].i * scale;
                const float dr = lr - rr, di = li - ri;
                CHECK(power[i] == ((lr * lr + li * li) * 0.5f + (rr * rr + ri * ri) * 0.5f));
                CHECK(difference[i] == (dr * dr + di * di) * 0.25f);
            }
            if (n < left.size()) CHECK(power[n] == -1 && difference[n] == -1 && input[n] == -1);
        }
    }
    // End at the final byte to cover partial vectors and unaligned starts.
    for (unsigned n = 0; n <= 513; ++n) {
        const unsigned start = 65536 - n;
        const auto* data = record->ram.data() + start;
        const auto* mask = voices->data() + start;
        CHECK(active.voiceOr(mask, n) == baseline.voiceOr(mask, n));
        for (bool changes : {false, true}) {
            const auto* old = changes ? previous->ram.data() + start : nullptr;
            CHECK(active.bits(data, old, n) == baseline.bits(data, old, n));
            for (bool density : {false, true})
                CHECK(active.sum(data, old, n, density) == baseline.sum(data, old, n, density));
            std::array<uint8_t, 515> result;
            result.fill(0x42);
            auto expected = result;
            baseline.merge(expected.data() + 1, data, old, n);
            active.merge(result.data() + 1, data, old, n);
            CHECK(result == expected);
        }
    }
    Metrics reference(baseline), selected;
    CHECK(reference.entropy(record->ram, true) == selected.entropy(record->ram, true));
    for (const auto [start, span, columns] : {std::array<unsigned, 3>{0, 65536, 1},
        {0, 65536, 256}, {13, 65523, 1919}, {1, 129, 19}, {65473, 63, 63}}) {
        for (bool bits : {false, true}) {
            for (auto view : {ViewConfig{Measurement::Data, bits}, ViewConfig{Measurement::Data, bits, true},
                ViewConfig{Measurement::Density, bits}, ViewConfig{Measurement::Activity, bits},
                ViewConfig{Measurement::Activity, bits, false, true}}) {
                view.start = start; view.span = span; view.columns = columns;
                const auto expected = reference.reduce(*record, previous.get(), view, voices.get());
                const auto actual = selected.reduce(*record, previous.get(), view, voices.get());
                CHECK(actual.valid && actual.values == expected.values && actual.background == expected.background);
                CHECK(actual.anyChange == expected.anyChange);
                if (view.measurement != Measurement::Activity) continue;
                for (unsigned x = 0; x < columns; ++x) {
                    const auto [begin, end] = bucketRange(start, span, columns, x);
                    unsigned access = 0;
                    for (unsigned a = begin; a < end; ++a) {
                        access |= (*voices)[a] << 3;
                        for (unsigned plane = 0; plane < 3; ++plane)
                            if (record->access[8192 * plane + (a >> 3)] & (1 << (a & 7))) access |= 1 << plane;
                    }
                    CHECK(actual.values[x] == static_cast<float>(access));
                }
            }
        }
    }
    record->ram.fill(255);
    CHECK(active.sum(record->ram.data(), nullptr, 65536, false) == 65536u * 255);
    const auto full = active.bits(record->ram.data(), nullptr, 65536);
    for (auto count : full.lanes) CHECK(count == 65536);
}
