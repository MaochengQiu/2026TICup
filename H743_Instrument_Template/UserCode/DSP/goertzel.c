#include "goertzel.h"

#include "app_config.h"

#include <stddef.h>
#include <string.h>
#include <math.h>

#define GOERTZEL_TWO_PI \
    (6.28318530717958647692f)

#define GOERTZEL_ONE_OVER_SQRT_TWO \
    (0.70710678118654752440f)

#define GOERTZEL_RAD_TO_DEG \
    (57.2957795130823208768f)

/*
 * Periodically normalize the Hann-window
 * oscillator to limit floating-point drift.
 */
#define GOERTZEL_NORMALIZE_INTERVAL \
    (128U)

static float32_t Goertzel_ClampFloat(
    float32_t value,
    float32_t minimum,
    float32_t maximum)
{
    if (value < minimum)
    {
        return minimum;
    }

    if (value > maximum)
    {
        return maximum;
    }

    return value;
}

bool Goertzel_Calculate(
    const uint16_t *samples,
    uint32_t sample_count,
    uint32_t sample_rate_hz,
    float32_t scale_v_per_code,
    float32_t target_frequency_hz,
    GoertzelResult *result)
{
    uint32_t i;
    uint64_t code_sum;

    float32_t mean_code;

    float32_t angular_step;
    float32_t angular_cosine;
    float32_t angular_sine;
    float32_t recurrence_coefficient;

    float32_t state_current;
    float32_t state_previous;
    float32_t state_previous_two;

    float32_t hann_step;
    float32_t hann_step_cosine;
    float32_t hann_step_sine;

    float32_t hann_cosine;
    float32_t hann_sine;
    float32_t hann_sum;

    float32_t square_sum;

    float32_t raw_real;
    float32_t raw_imaginary;

    float32_t phase_rotation;
    float32_t rotation_cosine;
    float32_t rotation_sine;

    float32_t corrected_real;
    float32_t corrected_imaginary;

    float32_t magnitude;
    float32_t amplitude_scale;

    float32_t target_power;
    float32_t input_power;

    if (result == NULL)
    {
        return false;
    }

    memset(
        result,
        0,
        sizeof(*result));

    result->sample_count =
        sample_count;

    result->sample_rate_hz =
        (float32_t)sample_rate_hz;

    result->target_frequency_hz =
        target_frequency_hz;

    if ((samples == NULL) ||
        (sample_count < 4U) ||
        (sample_rate_hz == 0U) ||
        (scale_v_per_code <= 0.0f))
    {
        result->input_invalid = true;
        return false;
    }

    if ((target_frequency_hz <= 0.0f) ||
        (target_frequency_hz >=
         (float32_t)sample_rate_hz *
         0.5f))
    {
        result->target_out_of_range = true;
        return false;
    }

    /*
     * Calculate the exact ADC block mean.
     */
    code_sum = 0ULL;

    for (i = 0U;
         i < sample_count;
         ++i)
    {
        code_sum +=
            (uint64_t)samples[i];
    }

    mean_code =
        (float32_t)(
            (double)code_sum /
            (double)sample_count);

    result->dc_volts =
        mean_code *
        scale_v_per_code;

    angular_step =
        GOERTZEL_TWO_PI *
        target_frequency_hz /
        (float32_t)sample_rate_hz;

    angular_cosine =
        cosf(angular_step);

    angular_sine =
        sinf(angular_step);

    recurrence_coefficient =
        2.0f *
        angular_cosine;

    /*
     * Symmetric Hann window:
     *
     * w[n] =
     * 0.5 - 0.5*cos(2*pi*n/(N-1))
     *
     * The window oscillator avoids storing
     * another 1024-element coefficient array.
     */
    hann_step =
        GOERTZEL_TWO_PI /
        (float32_t)(sample_count - 1U);

    hann_step_cosine =
        cosf(hann_step);

    hann_step_sine =
        sinf(hann_step);

    hann_cosine = 1.0f;
    hann_sine = 0.0f;

    hann_sum = 0.0f;
    square_sum = 0.0f;

    state_previous = 0.0f;
    state_previous_two = 0.0f;

    for (i = 0U;
         i < sample_count;
         ++i)
    {
        float32_t centered_volts;
        float32_t hann_coefficient;
        float32_t weighted_sample;

        float32_t next_hann_cosine;
        float32_t next_hann_sine;

        centered_volts =
            ((float32_t)samples[i] -
             mean_code) *
            scale_v_per_code;

        square_sum +=
            centered_volts *
            centered_volts;

        hann_coefficient =
            0.5f -
            0.5f *
            hann_cosine;

        hann_sum +=
            hann_coefficient;

        weighted_sample =
            centered_volts *
            hann_coefficient;

        /*
         * Goertzel recurrence:
         *
         * s[n] =
         * x[n] + 2*cos(w)*s[n-1] - s[n-2]
         */
        state_current =
            weighted_sample +
            recurrence_coefficient *
            state_previous -
            state_previous_two;

        state_previous_two =
            state_previous;

        state_previous =
            state_current;

        /*
         * Advance the Hann oscillator.
         */
        next_hann_cosine =
            hann_cosine *
            hann_step_cosine -
            hann_sine *
            hann_step_sine;

        next_hann_sine =
            hann_sine *
            hann_step_cosine +
            hann_cosine *
            hann_step_sine;

        hann_cosine =
            next_hann_cosine;

        hann_sine =
            next_hann_sine;

        if ((((i + 1U) %
              GOERTZEL_NORMALIZE_INTERVAL) ==
             0U) &&
            ((i + 1U) < sample_count))
        {
            float32_t oscillator_length;

            oscillator_length =
                sqrtf(
                    hann_cosine *
                    hann_cosine +
                    hann_sine *
                    hann_sine);

            if (oscillator_length > 0.0f)
            {
                hann_cosine /=
                    oscillator_length;

                hann_sine /=
                    oscillator_length;
            }
        }
    }

    result->input_rms_volts =
        sqrtf(
            square_sum /
            (float32_t)sample_count);

    if (result->input_rms_volts <
        APP_GOERTZEL_MIN_INPUT_RMS_V)
    {
        result->signal_too_small = true;
        return false;
    }

    if (!(hann_sum > 0.0f))
    {
        result->calculation_failed = true;
        return false;
    }

    /*
     * Standard Goertzel terminal output.
     *
     * This result contains a phase rotation of
     * +w*(N-1), corrected below so it matches:
     *
     * X(f) = sum(x[n] * exp(-j*w*n))
     */
    raw_real =
        state_previous -
        state_previous_two *
        angular_cosine;

    raw_imaginary =
        state_previous_two *
        angular_sine;

    phase_rotation =
        -angular_step *
        (float32_t)(sample_count - 1U);

    rotation_cosine =
        cosf(phase_rotation);

    rotation_sine =
        sinf(phase_rotation);

    corrected_real =
        raw_real *
        rotation_cosine -
        raw_imaginary *
        rotation_sine;

    corrected_imaginary =
        raw_real *
        rotation_sine +
        raw_imaginary *
        rotation_cosine;

    magnitude =
        sqrtf(
            corrected_real *
            corrected_real +
            corrected_imaginary *
            corrected_imaginary);

    if (magnitude != magnitude)
    {
        result->calculation_failed = true;
        return false;
    }

    /*
     * Hann coherent-gain amplitude recovery.
     *
     * window sum =
     * sample_count * coherent_gain
     */
    amplitude_scale =
        2.0f /
        hann_sum;

    result->real_part =
        corrected_real;

    result->imaginary_part =
        corrected_imaginary;

    result->amplitude_peak_volts =
        magnitude *
        amplitude_scale;

    result->amplitude_rms_volts =
        result->amplitude_peak_volts *
        GOERTZEL_ONE_OVER_SQRT_TWO;

    result->phase_radians =
        atan2f(
            corrected_imaginary,
            corrected_real);

    result->phase_degrees =
        result->phase_radians *
        GOERTZEL_RAD_TO_DEG;

    target_power =
        result->amplitude_rms_volts *
        result->amplitude_rms_volts;

    input_power =
        result->input_rms_volts *
        result->input_rms_volts;

    result->energy_ratio_percent =
        100.0f *
        target_power /
        input_power;

    result->energy_ratio_percent =
        Goertzel_ClampFloat(
            result->energy_ratio_percent,
            0.0f,
            100.0f);

    result->detected =
        (result->amplitude_rms_volts >=
         APP_GOERTZEL_MIN_TARGET_RMS_V) &&
        (result->energy_ratio_percent >=
         APP_GOERTZEL_MIN_ENERGY_PERCENT);

    result->valid = true;

    return true;
}
