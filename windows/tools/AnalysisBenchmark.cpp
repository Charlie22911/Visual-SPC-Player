#include "model/Metrics.h"
#include "model/StereoBins.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <random>
using namespace visual_spc;

namespace {
template<class Work>
double medianMicros(Work work) {
    constexpr int iterations = 100;
    std::array<double, 9> samples;
    work();
    for (auto& sample : samples) {
        const auto begin = std::chrono::steady_clock::now();
        for (int i = 0; i < iterations; ++i) work();
        sample = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - begin).count() / iterations;
    }
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2];
}
}
int main() {
    auto current = std::make_unique<HistoryRecord>(), previous = std::make_unique<HistoryRecord>();
    auto voices = std::make_unique<VoiceMasks>();
    std::mt19937 rng(42);
    for (unsigned i = 0; i < current->ram.size(); ++i) {
        current->ram[i] = static_cast<uint8_t>(rng());
        previous->ram[i] = i % 7 ? current->ram[i] : static_cast<uint8_t>(rng());
        if (i % 127 == 0) (*voices)[i] = static_cast<uint16_t>(rng() & 511);
    }
    for (auto& v : current->access) v = static_cast<uint8_t>(rng() & rng() & rng() & rng());
    Metrics baseline(baselineKernels()), metrics;
    std::printf("Baseline %s vs selected %s\n", baselineKernels().name, analysisBackendName());
    struct Case { const char* name; ViewConfig view; };
    const Case cases[] = {
        {"bytes", {Measurement::Data}},
        {"XOR bytes", {Measurement::Data, false, true}},
        {"bits", {Measurement::Data, true}},
        {"XOR bits", {Measurement::Data, true, true}},
        {"density", {Measurement::Density}},
        {"activity", {Measurement::Activity}},
        {"voice + bit underlay", {Measurement::Activity, true, false, true, 0, 65536, 256, true}},
        {"bit entropy", {Measurement::Entropy, true}},
    };
    double checksum = 0;
    for (unsigned columns : {256u, 1024u, 1919u}) {
        std::printf("%u columns, microseconds per 64 KiB row\n", columns);
        for (auto [name, config] : cases) {
            config.columns = columns;
            const auto run = [&](const Metrics& model) {
                return medianMicros([&] {
                    auto row = model.reduce(*current, previous.get(), config, config.voiceActivity ? voices.get() : nullptr);
                    checksum += row.values[columns / 2];
                });
            };
            const double reference = run(baseline), selected = run(metrics);
            std::printf("%-24s %8.2f %8.2f %6.2fx\n", name, reference, selected, reference / selected);
        }
    }
    std::printf("Stereo window and power, microseconds per row excluding FFT\n");
    std::uniform_real_distribution<float> value(-1.0f, 1.0f);
    for (unsigned size : {1024u, 2048u, 4096u, 8192u, 16384u}) {
        const unsigned count = size / 2 + 1;
        std::vector<kiss_fft_cpx> left(count), right(count);
        std::vector<float> weights(size), samples(size), input(size), power(count), difference(count);
        for (auto& v : weights) v = value(rng);
        for (auto& v : samples) v = value(rng);
        for (auto& v : left) v = {value(rng), value(rng)};
        for (auto& v : right) v = {value(rng), value(rng)};
        const auto run = [&](const AnalysisKernels& kernels) {
            return medianMicros([&] {
                for (unsigned channel = 0; channel < 2; ++channel) {
                    kernels.window(input.data(), samples.data(), weights.data(), size);
                    checksum += input[channel];
                }
                kernels.stereo({left.data(), right.data(), power.data(), difference.data(), count, size * 0.5f});
                checksum += power[13] + difference[7];
            });
        };
        const double reference = run(baselineKernels()), selected = run(analysisKernels());
        std::printf("%-24u %8.2f %8.2f %6.2fx\n", size, reference, selected, reference / selected);
    }
    std::printf("Checksum %.9g\n", checksum);
}
