#ifndef SPC_SPECTRUM_H
#define SPC_SPECTRUM_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { SPC_SPECTRUM_MAX_FFT = 16384, SPC_SPECTRUM_MAX_BINS = SPC_SPECTRUM_MAX_FFT / 2 + 1 };

static inline int spc_spectrum_valid_config(unsigned fft_size, unsigned hop_size) {
    if (fft_size < 1024 || fft_size > SPC_SPECTRUM_MAX_FFT || (fft_size & (fft_size - 1))) return 0;
    // At hop 64, a full 16384-point history exceeds the display memory budget.
    const unsigned min_hop = fft_size == SPC_SPECTRUM_MAX_FFT ? 128 : 64;
    return hop_size >= min_hop && hop_size <= 2048 && hop_size <= fft_size && !(hop_size & (hop_size - 1));
}

/* Fixed storage: no allocation in push; at most eight rows per 512-frame packet. */
int spc_spectrum_configure(unsigned fft_size, unsigned hop_size);
void spc_spectrum_reset(void);
int16_t *spc_spectrum_input(void);
const float *spc_spectrum_output(void);
unsigned spc_spectrum_push(unsigned frames);
unsigned spc_spectrum_offset(unsigned row);
#ifdef __cplusplus
}
#endif
#endif
