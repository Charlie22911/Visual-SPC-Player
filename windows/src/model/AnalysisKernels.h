#pragma once
#include <cstddef>
#include <cstdint>

namespace visual_spc {
// One bucket spans at most 64 KiB. A non-null previous pointer selects XOR
// before reduction or merging. Bit counts follow the renderer's MSB-first order.
struct BitCounts {
    uint32_t lanes[8];
    bool operator==(const BitCounts&) const = default;
};
struct StereoBins;
struct AnalysisKernels {
    const char* name;
    BitCounts (*bits)(const uint8_t* data, const uint8_t* previous, size_t count) noexcept;
    uint32_t (*sum)(const uint8_t* data, const uint8_t* previous, size_t count, bool density) noexcept;
    unsigned (*voiceOr)(const uint16_t* voices, size_t count) noexcept;
    void (*merge)(uint8_t* dest, const uint8_t* data, const uint8_t* previous, size_t count) noexcept;
    void (*window)(float* dest, const float* samples, const float* weights, size_t count) noexcept;
    void (*stereo)(const StereoBins& bins) noexcept;
};
const AnalysisKernels& baselineKernels() noexcept;
const AnalysisKernels& analysisKernels() noexcept;
const char* analysisBackendName() noexcept;
}
