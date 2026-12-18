#include "single_dft.h"

#include <stddef.h>
#include <string.h>
#include <math.h>

#define SINGLE_DFT_TWO_PI \
    (6.28318530717958647692f)

#define SINGLE_DFT_ONE_OVER_SQRT_TWO \
    (0.70710678118654752440f)

#define SINGLE_DFT_NORMALIZE_INTERVAL \
    (128U)

bool SingleDFT_Calculate(
    const float32_t *samples,
    const float32_t *window,
    uint32_t sample_count,
    float32_t sample_rate_hz,
    float32_t frequency_hz,
    float32_t window_coherent_gain,
    SingleDFTResult *result)
{
    uint32_t i;

    float32_t angular_step;
    float32_t step_cosine;
    float32_t step_sine;

    float32_t oscillator_cosine;
    float32_t oscillator_sine;

    float32_t real_sum;
    float32_t imaginary_sum;

    float32_t magnitude;
    float32_t amplitude_scale;

    if (result == NULL)
    {
        return false;
    }

    memset(
        result,
        0,
        sizeof(*result));

    if ((samples == NULL) ||
        (window == NULL) ||
        (sample_count < 4U) ||
        (sample_rate_hz <= 0.0f) ||
        (frequency_hz <= 0.0f) ||
        (frequency_hz >=
         sample_rate_hz * 0.5f) ||
        (window_coherent_gain <= 0.0f))
    {
        return false;
    }

    angular_step =
        SINGLE_DFT_TWO_PI *
        frequency_hz /
        sample_rate_hz;

    step_cosine =
        cosf(angular_step);

    step_sine =
        sinf(angular_step);

    oscillator_cosine = 1.0f;
    oscillator_sine = 0.0f;

    real_sum = 0.0f;
    imaginary_sum = 0.0f;

    for (i = 0U;
         i < sample_count;
         ++i)
    {
        float32_t weighted_sample;

        float32_t next_cosine;
        float32_t next_sine;

        weighted_sample =
            samples[i] *
            window[i];

        /*
         * X(f) = sum(x[n] * exp(-j*w*n))
         */
        real_sum +=
            weighted_sample *
            oscillator_cosine;

        imaginary_sum -=
            weighted_sample *
            oscillator_sine;

        next_cosine =
            oscillator_cosine *
            step_cosine -
            oscillator_sine *
            step_sine;

        next_sine =
            oscillator_sine *
            step_cosine +
            oscillator_cosine *
            step_sine;

        oscillator_cosine =
            next_cosine;

        oscillator_sine =
            next_sine;

        /*
         * ÒÖÖÆµÝÍÆÕñµ´Æ÷µÄ¸¡µã³¤¶ÈÆ¯ÒÆ¡£
         */
        if ((((i + 1U) %
              SINGLE_DFT_NORMALIZE_INTERVAL) ==
             0U) &&
            ((i + 1U) < sample_count))
        {
            float32_t oscillator_length;

            oscillator_length =
                sqrtf(
                    oscillator_cosine *
                    oscillator_cosine +
                    oscillator_sine *
                    oscillator_sine);

            if (oscillator_length > 0.0f)
            {
                oscillator_cosine /=
                    oscillator_length;

                oscillator_sine /=
                    oscillator_length;
            }
        }
    }

    magnitude =
        sqrtf(
            real_sum * real_sum +
            imaginary_sum * imaginary_sum);

    /*
     * µ¥±ßÆµÆ×·ùÖµ»Ö¸´£º
     *
     * Apeak =
     * 2 * |X(f)| /
     * (N * coherent_gain)
     */
    amplitude_scale =
        2.0f /
        ((float32_t)sample_count *
         window_coherent_gain);

    result->frequency_hz =
        frequency_hz;

    result->real_part =
        real_sum;

    result->imaginary_part =
        imaginary_sum;

    result->amplitude_peak_volts =
        magnitude *
        amplitude_scale;

    result->amplitude_rms_volts =
        result->amplitude_peak_volts *
        SINGLE_DFT_ONE_OVER_SQRT_TWO;

    result->phase_radians =
        atan2f(
            imaginary_sum,
            real_sum);

    result->valid = true;

    return true;
}
