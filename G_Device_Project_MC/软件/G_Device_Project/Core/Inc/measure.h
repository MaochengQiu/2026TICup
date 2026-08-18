#ifndef __MEASURE_H__
#define __MEASURE_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "app_config.h"
#include "interference.h"

typedef struct
{
    float32_t freq_hz;
    float32_t amp_v;        /* BNC-side sine peak amplitude */
    float32_t phase_rad;    /* phase for A*sin(wt+phase) */
    float32_t cos_coeff_v;  /* BNC-side coefficient of cos(wt) */
    float32_t sin_coeff_v;  /* BNC-side coefficient of sin(wt) */
    uint16_t harmonic_order;
} SpectrumLine_t;

typedef struct
{
    ProcessMode_t mode;
    uint32_t clip_count;
    float32_t jammer_freq_hz;
    float32_t jammer_amp_adc_v;

    float32_t f0_hz;
    uint8_t n_lines;
    SpectrumLine_t lines[APP_MAX_SPECTRUM_LINES];

    float32_t upp_recon_v;
    float32_t upp_raw_v;
    float32_t urms_v;          /* true RMS of reconstructed calibrated period */
    float32_t urms_energy_v;   /* independent spectral-energy cross-check */
    float32_t urms_raw_v;      /* nominal-gain raw-frame diagnostic only */

    float32_t waveform[APP_WAVEFORM_POINTS];
    uint16_t waveform_len;

    uint32_t fft_time_us;
    uint32_t total_time_us;
} MeasureResult_t;

void Measure_Process(const uint16_t *raw_frame, uint32_t n, float32_t fs,
                     float32_t band_lo, float32_t band_hi,
                     uint8_t cycles_to_show, MeasureResult_t *out);

#ifdef __cplusplus
}
#endif
#endif
