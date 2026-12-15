#include "spectrum.h"
#include "kiss_fftr.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#ifdef __wasm_simd128__
#include <wasm_simd128.h>
#endif

enum { MAX_ROWS = 8 };
static unsigned size = 0, hop = 0, write_at = 0, available = 0, since_row = 0;
static kiss_fftr_cfg fft;
static int16_t pcm[1024];
static float window[SPC_SPECTRUM_MAX_FFT], left[SPC_SPECTRUM_MAX_FFT], right[SPC_SPECTRUM_MAX_FFT], input[SPC_SPECTRUM_MAX_FFT];
static kiss_fft_cpx output[SPC_SPECTRUM_MAX_BINS], left_output[SPC_SPECTRUM_MAX_BINS];
static float rows[MAX_ROWS * SPC_SPECTRUM_MAX_BINS * 2], window_sum;
static unsigned offsets[MAX_ROWS];

void spc_spectrum_reset(void) { write_at = available = since_row = 0; }
int spc_spectrum_configure(unsigned fft_size, unsigned hop_size) {
    if (!spc_spectrum_valid_config(fft_size, hop_size)) return -1;
    kiss_fftr_cfg replacement = kiss_fftr_alloc((int)fft_size, 0, NULL, NULL);
    if (!replacement) return -2;
    if (fft) kiss_fftr_free(fft);
    fft = replacement; size = fft_size; hop = hop_size; window_sum = 0;
    for (unsigned i = 0; i < size; ++i) {
        window[i] = (float)(0.5 - 0.5 * cos(6.2831853071795864769 * i / size));
        window_sum += window[i];
    }
    spc_spectrum_reset();
    return 0;
}
int16_t *spc_spectrum_input(void) { return pcm; }
const float *spc_spectrum_output(void) { return rows; }
unsigned spc_spectrum_offset(unsigned row) { return row < MAX_ROWS ? offsets[row] : 0; }
static void apply_window(const float *samples, unsigned start, unsigned end) {
    unsigned i = start;
#ifdef __wasm_simd128__
    for (; i + 4 <= end; i += 4) {
        v128_t values = wasm_v128_load(samples + (i - start));
        wasm_v128_store(input + i, wasm_f32x4_mul(values, wasm_v128_load(window + i)));
    }
#endif
    for (; i < end; ++i) input[i] = samples[i - start] * window[i];
}
static void transform_channel(const float *samples, kiss_fft_cpx *bins) {
    const unsigned tail = size - write_at;
    apply_window(samples + write_at, 0, tail);
    apply_window(samples, tail, size);
    kiss_fftr(fft, input, bins);
}
static void store_bin(float *result, unsigned b, float scale) {
    const float lr = left_output[b].r * scale, li = left_output[b].i * scale;
    const float rr = output[b].r * scale, ri = output[b].i * scale;
    const float dr = lr - rr, di = li - ri;
    result[b * 2] = (lr * lr + li * li) * 0.5f + (rr * rr + ri * ri) * 0.5f;
    result[b * 2 + 1] = (dr * dr + di * di) * 0.25f;
}
#ifdef __wasm_simd128__
static v128_t magnitude_squared(v128_t real, v128_t imag) {
    return wasm_f32x4_add(wasm_f32x4_mul(real, real), wasm_f32x4_mul(imag, imag));
}
// Deinterleave four complex bins per channel, then pack (mean, difference) pairs.
static void store_four(float *result, unsigned b, v128_t scale) {
    const v128_t l0 = wasm_v128_load(left_output + b), l1 = wasm_v128_load(left_output + b + 2);
    const v128_t r0 = wasm_v128_load(output + b), r1 = wasm_v128_load(output + b + 2);
    const v128_t lr = wasm_f32x4_mul(wasm_i32x4_shuffle(l0, l1, 0, 2, 4, 6), scale);
    const v128_t li = wasm_f32x4_mul(wasm_i32x4_shuffle(l0, l1, 1, 3, 5, 7), scale);
    const v128_t rr = wasm_f32x4_mul(wasm_i32x4_shuffle(r0, r1, 0, 2, 4, 6), scale);
    const v128_t ri = wasm_f32x4_mul(wasm_i32x4_shuffle(r0, r1, 1, 3, 5, 7), scale);
    const v128_t half = wasm_f32x4_splat(0.5f);
    const v128_t mean = wasm_f32x4_add(wasm_f32x4_mul(magnitude_squared(lr, li), half),
                                       wasm_f32x4_mul(magnitude_squared(rr, ri), half));
    const v128_t delta = magnitude_squared(wasm_f32x4_sub(lr, rr), wasm_f32x4_sub(li, ri));
    const v128_t difference = wasm_f32x4_mul(delta, wasm_f32x4_splat(0.25f));
    wasm_v128_store(result + b * 2, wasm_i32x4_shuffle(mean, difference, 0, 4, 1, 5));
    wasm_v128_store(result + b * 2 + 4, wasm_i32x4_shuffle(mean, difference, 2, 6, 3, 7));
}
#endif
static void transform(unsigned row) {
    const unsigned nyquist = size / 2;
    const float edge_scale = 1.0f / window_sum, scale = 2.0f / window_sum;
    float *result = rows + row * (nyquist + 1) * 2;
    transform_channel(left, left_output);
    transform_channel(right, output);
    store_bin(result, 0, edge_scale);
    unsigned b = 1;
#ifdef __wasm_simd128__
    for (; b + 4 <= nyquist; b += 4) store_four(result, b, wasm_f32x4_splat(scale));
#endif
    for (; b < nyquist; ++b) store_bin(result, b, scale);
    store_bin(result, nyquist, edge_scale);
}
unsigned spc_spectrum_push(unsigned frames) {
    if (!fft || !frames || frames > 512) return 0;
    unsigned count = 0;
    for (unsigned i = 0; i < frames; ++i) {
        left[write_at] = pcm[i * 2] / 32768.0f; right[write_at] = pcm[i * 2 + 1] / 32768.0f;
        if (++write_at == size) write_at = 0;
        if (available < size) {
            if (++available != size) continue;
        } else if (++since_row != hop) continue;
        since_row = 0; offsets[count] = i + 1; transform(count++);
    }
    return count;
}
