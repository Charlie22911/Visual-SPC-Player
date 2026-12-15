#include "AnalysisKernels.h"
#include "StereoBins.h"
#include <algorithm>
#include <array>
#ifdef SPC_HAVE_AVX2
#include <intrin.h>
#endif

namespace visual_spc {
namespace {
BitCounts bits(const uint8_t* data, const uint8_t* previous, size_t count) noexcept {
    // Spread the eight bits into byte counters. Flush after 255 inputs so
    // even all-ones data cannot carry into the next plane.
    static constexpr auto planes = [] {
        std::array<uint64_t, 256> table{};
        for (unsigned v = 0; v < table.size(); ++v)
            for (unsigned lane = 0; lane < 8; ++lane)
                table[v] |= uint64_t((v >> (7 - lane)) & 1) << (lane * 8);
        return table;
    }();
    BitCounts result{};
    for (size_t i = 0; i < count;) {
        const size_t end = std::min(count, i + 255);
        uint64_t packed = 0;
        if (previous) for (; i < end; ++i) packed += planes[data[i] ^ previous[i]];
        else for (; i < end; ++i) packed += planes[data[i]];
        for (unsigned lane = 0; lane < 8; ++lane)
            result.lanes[lane] += (packed >> (lane * 8)) & 255;
    }
    return result;
}
uint32_t sum(const uint8_t* data, const uint8_t* previous, size_t count, bool density) noexcept {
    uint32_t result = 0;
    for (size_t i = 0; i < count; ++i) {
        const auto value = previous ? data[i] ^ previous[i] : data[i];
        result += density ? value != 0 : value;
    }
    return result;
}
unsigned voiceOr(const uint16_t* voices, size_t count) noexcept {
    unsigned result = 0;
    for (size_t i = 0; i < count; ++i) result |= voices[i];
    return result;
}
void merge(uint8_t* dest, const uint8_t* data, const uint8_t* previous, size_t count) noexcept {
    if (previous) for (size_t i = 0; i < count; ++i) dest[i] |= data[i] ^ previous[i];
    else for (size_t i = 0; i < count; ++i) dest[i] |= data[i];
}
void window(float* dest, const float* samples, const float* weights, size_t count) noexcept {
    for (size_t i = 0; i < count; ++i) dest[i] = samples[i] * weights[i];
}
void stereo(const StereoBins& bins) noexcept {
    const float single = 1.0f / bins.windowSum, doubled = 2.0f / bins.windowSum;
    for (unsigned i = 0; i < bins.count; ++i)
        storeBin(bins, i, i == 0 || i + 1 == bins.count ? single : doubled);
}
#ifdef SPC_HAVE_AVX2
bool supportsAvx2() noexcept {
    int cpu[4];
    __cpuid(cpu, 0);
    if (cpu[0] < 7) return false;
    __cpuidex(cpu, 1, 0);
    constexpr int required = (1 << 23) | (1 << 27) | (1 << 28); // POPCNT, OSXSAVE, AVX
    if ((cpu[2] & required) != required || (_xgetbv(0) & 6) != 6) return false; // XMM and YMM state
    __cpuidex(cpu, 7, 0);
    return (cpu[1] & (1 << 5)) != 0;
}
#endif
}

const AnalysisKernels& baselineKernels() noexcept {
#if defined(_M_X64) || defined(__x86_64__)
    constexpr const char* name = "SSE2";
#else
    constexpr const char* name = "Scalar";
#endif
    static constexpr AnalysisKernels kernels{name, bits, sum, voiceOr, merge, window, stereo};
    return kernels;
}
#ifdef SPC_HAVE_AVX2
const AnalysisKernels& avx2Kernels() noexcept;
#endif
const AnalysisKernels& analysisKernels() noexcept {
#ifdef SPC_HAVE_AVX2
    static const auto& selected = supportsAvx2() ? avx2Kernels() : baselineKernels();
    return selected;
#else
    return baselineKernels();
#endif
}
const char* analysisBackendName() noexcept { return analysisKernels().name; }
}
