#ifndef __FFT_ENGINE_H__
#define __FFT_ENGINE_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "app_config.h"

void FFT_Init(void);
void FFT_ApplyHannWindow(float32_t *data, uint32_t n);
void fft_radix2(float32_t *re, float32_t *im, uint32_t n);
void FFT_ComputeMagnitude(const float32_t *re, const float32_t *im,
                          float32_t *mag, uint32_t n);
float32_t FFT_ParabolicInterpolate(const float32_t *mag,
                                   uint32_t peak_bin, uint32_t n);

/* Refines a coarse FFT peak by evaluating a Hann-windowed single-frequency DFT
 * around the coarse estimate. Returns frequency in Hz. */
float32_t FFT_RefineFrequency(const float32_t *windowed, uint32_t n,
                              float32_t fs, float32_t coarse_freq_hz,
                              float32_t half_span_hz);

/* Joint least-squares fit of up to APP_MAX_SPECTRUM_LINES tones:
 * x[n] ~= sum(cos_coeff[k]*cos(wk*n) + sin_coeff[k]*sin(wk*n)).
 * This avoids phase-reference ambiguity and reduces cross-talk among harmonics. */
uint8_t FFT_JointToneFit(const float32_t *samples, uint32_t n, float32_t fs,
                         const float32_t *freqs_hz, uint8_t tone_count,
                         float32_t *cos_coeff, float32_t *sin_coeff);

/* Kept for compatibility/diagnostics. The returned phase is the complex DFT
 * phase of the Hann-windowed input; waveform reconstruction should use the
 * joint-fit coefficients instead. */
float32_t Goertzel_Mag(const float32_t *samples, uint32_t n, float32_t fs,
                       float32_t target_freq, float32_t *out_phase);

#ifdef __cplusplus
}
#endif
#endif
