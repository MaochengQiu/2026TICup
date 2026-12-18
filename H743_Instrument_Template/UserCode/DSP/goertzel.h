#ifndef GOERTZEL_H
#define GOERTZEL_H

#include <stdint.h>
#include <stdbool.h>

#include "arm_math.h"

typedef struct
{
    bool valid;
    bool detected;

    bool input_invalid;
    bool target_out_of_range;
    bool signal_too_small;
    bool calculation_failed;

    uint32_t sample_count;

    float32_t sample_rate_hz;
    float32_t target_frequency_hz;

    /*
     * Original ADC block DC level.
     */
    float32_t dc_volts;

    /*
     * RMS of the complete AC input signal.
     */
    float32_t input_rms_volts;

    /*
     * Hann-windowed complex DFT result at the
     * requested target frequency.
     */
    float32_t real_part;
    float32_t imaginary_part;

    /*
     * Recovered sinusoidal target component.
     */
    float32_t amplitude_peak_volts;
    float32_t amplitude_rms_volts;

    /*
     * Phase referenced to cosine at sample zero.
     */
    float32_t phase_radians;
    float32_t phase_degrees;

    /*
     * Estimated target-component power divided
     * by total AC input power, 0 to 100 percent.
     */
    float32_t energy_ratio_percent;

} GoertzelResult;

bool Goertzel_Calculate(
    const uint16_t *samples,
    uint32_t sample_count,
    uint32_t sample_rate_hz,
    float32_t scale_v_per_code,
    float32_t target_frequency_hz,
    GoertzelResult *result);

#endif
