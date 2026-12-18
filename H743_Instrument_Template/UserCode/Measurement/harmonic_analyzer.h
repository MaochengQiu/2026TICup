#ifndef HARMONIC_ANALYZER_H
#define HARMONIC_ANALYZER_H

#include <stdint.h>
#include <stdbool.h>

#include "arm_math.h"
#include "app_config.h"

typedef struct
{
    bool valid;

    bool frequency_invalid;
    bool fundamental_too_small;
    bool nyquist_limited;
    bool calculation_failed;

    uint32_t requested_max_order;
    uint32_t analyzed_max_order;

    float32_t sample_rate_hz;
    float32_t fundamental_frequency_hz;

    float32_t dc_volts;

    /*
     * 下标0不使用。
     *
     * harmonic_peak_volts[1]为基波峰值，
     * harmonic_peak_volts[2]为二次谐波峰值。
     */
    float32_t harmonic_peak_volts[
        APP_HARMONIC_MAX_ORDER + 1U];

    float32_t harmonic_rms_volts[
        APP_HARMONIC_MAX_ORDER + 1U];

    /*
     * 相对于基波的百分比。
     *
     * harmonic_percent[1]固定为100%。
     */
    float32_t harmonic_percent[
        APP_HARMONIC_MAX_ORDER + 1U];

    float32_t harmonic_phase_radians[
        APP_HARMONIC_MAX_ORDER + 1U];

} HarmonicAnalyzerResult;

bool HarmonicAnalyzer_Init(void);

bool HarmonicAnalyzer_Calculate(
    const uint16_t *samples,
    uint32_t sample_count,
    uint32_t sample_rate_hz,
    float32_t scale_v_per_code,
    float32_t fundamental_frequency_hz,
    HarmonicAnalyzerResult *result);

#endif
