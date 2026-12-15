#pragma once
#include "vendor/kissfft/kiss_fft.h"

namespace visual_spc {
struct StereoBins {
    const kiss_fft_cpx* left;
    const kiss_fft_cpx* right;
    float* power;
    float* difference;
    unsigned count; // Includes DC and Nyquist.
    float windowSum;
};

// Also used for the endpoints and any short tail of the AVX2 transform.
static inline void storeBin(const StereoBins& bins, unsigned i, float scale) noexcept {
    const float lr = bins.left[i].r * scale, li = bins.left[i].i * scale;
    const float rr = bins.right[i].r * scale, ri = bins.right[i].i * scale;
    const float dr = lr - rr, di = li - ri;
    bins.power[i] = (lr * lr + li * li) * 0.5f + (rr * rr + ri * ri) * 0.5f;
    bins.difference[i] = (dr * dr + di * di) * 0.25f;
}
}
