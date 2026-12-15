#include "AnalysisKernels.h"
#include "StereoBins.h"
#include <immintrin.h>

namespace visual_spc {
namespace {
inline __m256i load(const void* p) noexcept {
    return _mm256_loadu_si256(static_cast<const __m256i*>(p));
}
inline __m256i values(const uint8_t* data, const uint8_t* previous, size_t offset) noexcept {
    const auto bytes = load(data + offset);
    return previous ? _mm256_xor_si256(bytes, load(previous + offset)) : bytes;
}
// Each movemask extracts one plane. Up to seven shifts keep adjacent bytes'
// bits below the sign bit, even though the shift operates on 16-bit words.
template<int lane>
inline uint32_t countPlane(__m256i bytes) noexcept {
    return _mm_popcnt_u32(_mm256_movemask_epi8(_mm256_slli_epi16(bytes, lane)));
}
BitCounts bits(const uint8_t* data, const uint8_t* previous, size_t count) noexcept {
    BitCounts result{};
    size_t i = 0;
    for (; i + 32 <= count; i += 32) {
        const auto bytes = values(data, previous, i);
        result.lanes[0] += countPlane<0>(bytes); result.lanes[1] += countPlane<1>(bytes);
        result.lanes[2] += countPlane<2>(bytes); result.lanes[3] += countPlane<3>(bytes);
        result.lanes[4] += countPlane<4>(bytes); result.lanes[5] += countPlane<5>(bytes);
        result.lanes[6] += countPlane<6>(bytes); result.lanes[7] += countPlane<7>(bytes);
    }
    for (; i < count; ++i) {
        const auto value = previous ? data[i] ^ previous[i] : data[i];
        for (unsigned lane = 0; lane < 8; ++lane) result.lanes[lane] += (value >> (7 - lane)) & 1;
    }
    return result;
}
uint32_t sum(const uint8_t* data, const uint8_t* previous, size_t count, bool density) noexcept {
    size_t i = 0;
    uint32_t result = 0;
    const auto zero = _mm256_setzero_si256();
    if (density) {
        for (; i + 32 <= count; i += 32) {
            const auto equal = _mm256_cmpeq_epi8(values(data, previous, i), zero);
            result += 32 - _mm_popcnt_u32(_mm256_movemask_epi8(equal));
        }
    } else if (count >= 32) {
        auto total = zero;
        for (; i + 32 <= count; i += 32)
            total = _mm256_add_epi64(total, _mm256_sad_epu8(values(data, previous, i), zero));
        const auto pair = _mm_add_epi64(_mm256_castsi256_si128(total), _mm256_extracti128_si256(total, 1));
        result = _mm_cvtsi128_si32(_mm_add_epi64(pair, _mm_srli_si128(pair, 8)));
    }
    for (; i < count; ++i) {
        const auto value = previous ? data[i] ^ previous[i] : data[i];
        result += density ? value != 0 : value;
    }
    return result;
}
unsigned voiceOr(const uint16_t* voices, size_t count) noexcept {
    auto total = _mm256_setzero_si256();
    size_t i = 0;
    for (; i + 16 <= count; i += 16) total = _mm256_or_si256(total, load(voices + i));
    auto lanes = _mm_or_si128(_mm256_castsi256_si128(total), _mm256_extracti128_si256(total, 1));
    lanes = _mm_or_si128(lanes, _mm_srli_si128(lanes, 8));
    lanes = _mm_or_si128(lanes, _mm_srli_si128(lanes, 4));
    unsigned result = _mm_extract_epi16(_mm_or_si128(lanes, _mm_srli_si128(lanes, 2)), 0);
    for (; i < count; ++i) result |= voices[i];
    return result;
}
void merge(uint8_t* dest, const uint8_t* data, const uint8_t* previous, size_t count) noexcept {
    size_t i = 0;
    for (; i + 32 <= count; i += 32) {
        const auto merged = _mm256_or_si256(load(dest + i), values(data, previous, i));
        _mm256_storeu_si256(reinterpret_cast<__m256i*>(dest + i), merged);
    }
    for (; i < count; ++i) dest[i] |= previous ? data[i] ^ previous[i] : data[i];
}
void window(float* dest, const float* samples, const float* weights, size_t count) noexcept {
    size_t i = 0;
    for (; i + 8 <= count; i += 8)
        _mm256_storeu_ps(dest + i, _mm256_mul_ps(_mm256_loadu_ps(samples + i), _mm256_loadu_ps(weights + i)));
    for (; i < count; ++i) dest[i] = samples[i] * weights[i];
}
inline __m256 scaled(const kiss_fft_cpx* source, __m256 scale) noexcept {
    static_assert(sizeof(kiss_fft_cpx) == 2 * sizeof(float));
    return _mm256_mul_ps(_mm256_castsi256_ps(load(source)), scale);
}
inline __m256 magnitudeSquared(__m256 first, __m256 second) noexcept {
    return _mm256_hadd_ps(_mm256_mul_ps(first, first), _mm256_mul_ps(second, second));
}
inline void storeMagnitudes(float* dest, __m256 values) noexcept {
    // Horizontal addition works in 128-bit halves: 01 45 23 67 -> 01 23 45 67.
    const auto ordered = _mm256_permute4x64_pd(_mm256_castps_pd(values), _MM_SHUFFLE(3, 1, 2, 0));
    _mm256_storeu_ps(dest, _mm256_castpd_ps(ordered));
}
void stereo(const StereoBins& bins) noexcept {
    const float single = 1.0f / bins.windowSum, doubled = 2.0f / bins.windowSum;
    const auto scale = _mm256_set1_ps(doubled);
    const auto half = _mm256_set1_ps(0.5f), quarter = _mm256_set1_ps(0.25f);
    auto firstScale = _mm256_blend_ps(scale, _mm256_set1_ps(single), 3); // DC
    unsigned i = 0;
    for (; i + 8 < bins.count; i += 8) {
        const auto left0 = scaled(bins.left + i, firstScale), left1 = scaled(bins.left + i + 4, scale);
        const auto right0 = scaled(bins.right + i, firstScale), right1 = scaled(bins.right + i + 4, scale);
        firstScale = scale;
        const auto left = _mm256_mul_ps(magnitudeSquared(left0, left1), half);
        const auto right = _mm256_mul_ps(magnitudeSquared(right0, right1), half);
        const auto difference = magnitudeSquared(_mm256_sub_ps(left0, right0), _mm256_sub_ps(left1, right1));
        storeMagnitudes(bins.power + i, _mm256_add_ps(left, right));
        storeMagnitudes(bins.difference + i, _mm256_mul_ps(difference, quarter));
    }
    for (; i < bins.count; ++i)
        storeBin(bins, i, i == 0 || i + 1 == bins.count ? single : doubled);
}
}
const AnalysisKernels& avx2Kernels() noexcept {
    static constexpr AnalysisKernels kernels{"AVX2", bits, sum, voiceOr, merge, window, stereo};
    return kernels;
}
}
