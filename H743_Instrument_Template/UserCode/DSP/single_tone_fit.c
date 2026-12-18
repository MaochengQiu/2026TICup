#include "single_tone_fit.h"

#include <stddef.h>
#include <string.h>
#include <math.h>

#define SINGLE_TONE_FIT_TWO_PI \
    (6.28318530717958647692f)

#define SINGLE_TONE_FIT_DETERMINANT_EPSILON \
    (1.0e-12f)

#define SINGLE_TONE_FIT_NORMALIZE_INTERVAL \
    (128U)

#define SINGLE_TONE_FIT_ONE_OVER_SQRT_TWO \
    (0.70710678118654752440f)

bool SingleToneFit_Calculate(
    const float32_t *samples,
    uint32_t sample_count,
    float32_t sample_rate_hz,
    float32_t frequency_hz,
    SingleToneFitResult *result)
{
    uint32_t i;

    float32_t angular_step;
    float32_t step_cosine;
    float32_t step_sine;

    float32_t oscillator_cosine;
    float32_t oscillator_sine;

    float32_t sum_x;
    float32_t sum_cosine;
    float32_t sum_sine;

    float32_t sum_cosine_square;
    float32_t sum_sine_square;
    float32_t sum_cosine_sine;

    float32_t sum_x_cosine;
    float32_t sum_x_sine;

    float32_t centered_cosine_square;
    float32_t centered_sine_square;
    float32_t centered_cosine_sine;

    float32_t centered_x_cosine;
    float32_t centered_x_sine;

    float32_t determinant;

    float32_t cosine_coefficient;
    float32_t sine_coefficient;

    float32_t inverse_count;

    if (result == NULL)
    {
        return false;
    }

    memset(
        result,
        0,
        sizeof(*result));

    if ((samples == NULL) ||
        (sample_count < 4U) ||
        (sample_rate_hz <= 0.0f) ||
        (frequency_hz <= 0.0f) ||
        (frequency_hz >=
         sample_rate_hz * 0.5f))
    {
        return false;
    }

    angular_step =
        SINGLE_TONE_FIT_TWO_PI *
        frequency_hz /
        sample_rate_hz;

    step_cosine =
        cosf(angular_step);

    step_sine =
        sinf(angular_step);

    oscillator_cosine = 1.0f;
    oscillator_sine = 0.0f;

    sum_x = 0.0f;
    sum_cosine = 0.0f;
    sum_sine = 0.0f;

    sum_cosine_square = 0.0f;
    sum_sine_square = 0.0f;
    sum_cosine_sine = 0.0f;

    sum_x_cosine = 0.0f;
    sum_x_sine = 0.0f;

    for (i = 0U;
         i < sample_count;
         ++i)
    {
        float32_t sample;
        float32_t next_cosine;
        float32_t next_sine;

        sample = samples[i];

        sum_x += sample;

        sum_cosine +=
            oscillator_cosine;

        sum_sine +=
            oscillator_sine;

        sum_cosine_square +=
            oscillator_cosine *
            oscillator_cosine;

        sum_sine_square +=
            oscillator_sine *
            oscillator_sine;

        sum_cosine_sine +=
            oscillator_cosine *
            oscillator_sine;

        sum_x_cosine +=
            sample *
            oscillator_cosine;

        sum_x_sine +=
            sample *
            oscillator_sine;

        /*
         * 递推产生下一点sin/cos，
         * 避免循环内反复调用sinf和cosf。
         */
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
         * 定期归一化，抑制浮点递推误差。
         */
        if ((((i + 1U) %
              SINGLE_TONE_FIT_NORMALIZE_INTERVAL) ==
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

    inverse_count =
        1.0f /
        (float32_t)sample_count;

    /*
     * 中心化sin/cos基函数，相当于同时拟合
     * 一个未知直流分量。
     */
    centered_cosine_square =
        sum_cosine_square -
        sum_cosine *
        sum_cosine *
        inverse_count;

    centered_sine_square =
        sum_sine_square -
        sum_sine *
        sum_sine *
        inverse_count;

    centered_cosine_sine =
        sum_cosine_sine -
        sum_cosine *
        sum_sine *
        inverse_count;

    centered_x_cosine =
        sum_x_cosine -
        sum_x *
        sum_cosine *
        inverse_count;

    centered_x_sine =
        sum_x_sine -
        sum_x *
        sum_sine *
        inverse_count;

    determinant =
        centered_cosine_square *
        centered_sine_square -
        centered_cosine_sine *
        centered_cosine_sine;

    if (fabsf(determinant) <
        SINGLE_TONE_FIT_DETERMINANT_EPSILON)
    {
        return false;
    }

    cosine_coefficient =
        (centered_x_cosine *
             centered_sine_square -
         centered_x_sine *
             centered_cosine_sine) /
        determinant;

    sine_coefficient =
        (centered_x_sine *
             centered_cosine_square -
         centered_x_cosine *
             centered_cosine_sine) /
        determinant;

    result->frequency_hz =
        frequency_hz;

    result->cosine_coefficient =
        cosine_coefficient;

    result->sine_coefficient =
        sine_coefficient;

    result->amplitude_volts =
        sqrtf(
            cosine_coefficient *
            cosine_coefficient +
            sine_coefficient *
            sine_coefficient);

    result->rms_volts =
        result->amplitude_volts *
        SINGLE_TONE_FIT_ONE_OVER_SQRT_TWO;

    /*
     * 因为：
     *
     * A*cos(wt + phase)
     * =
     * A*cos(phase)*cos(wt)
     * - A*sin(phase)*sin(wt)
     */
    result->phase_radians =
        atan2f(
            -sine_coefficient,
            cosine_coefficient);

    /*
     * 拟合出来的直流项：
     *
     * dc =
     * mean(x)
     * - a*mean(cos)
     * - b*mean(sin)
     */
    result->dc_volts =
        sum_x *
        inverse_count -
        cosine_coefficient *
        sum_cosine *
        inverse_count -
        sine_coefficient *
        sum_sine *
        inverse_count;

    /*
     * 投影到拟合子空间的能量指标。
     */
    result->score =
        cosine_coefficient *
            centered_x_cosine +
        sine_coefficient *
            centered_x_sine;

    if (result->score < 0.0f)
    {
        result->score = 0.0f;
    }

    result->valid = true;

    return true;
}
