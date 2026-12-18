#include "window.h"

#include <stddef.h>
#include <string.h>
#include <math.h>

#define WINDOW_TWO_PI \
    (6.28318530717958647692f)

bool Window_GenerateHann(
    float32_t *coefficients,
    uint32_t length,
    WindowInfo *info)
{
    uint32_t i;

    float32_t coefficient_sum;
    float32_t coefficient_square_sum;

    if (info == NULL)
    {
        return false;
    }

    memset(
        info,
        0,
        sizeof(*info));

    if ((coefficients == NULL) ||
        (length < 2U))
    {
        return false;
    }

    coefficient_sum = 0.0f;
    coefficient_square_sum = 0.0f;

    for (i = 0U; i < length; ++i)
    {
        float32_t phase;
        float32_t coefficient;

        phase =
            WINDOW_TWO_PI *
            (float32_t)i /
            (float32_t)(length - 1U);

        coefficient =
            0.5f -
            0.5f *
            cosf(phase);

        coefficients[i] =
            coefficient;

        coefficient_sum +=
            coefficient;

        coefficient_square_sum +=
            coefficient *
            coefficient;
    }

    info->coherent_gain =
        coefficient_sum /
        (float32_t)length;

    info->rms_gain =
        sqrtf(
            coefficient_square_sum /
            (float32_t)length);

    if ((info->coherent_gain <= 0.0f) ||
        (info->rms_gain <= 0.0f))
    {
        return false;
    }

    info->valid = true;
    info->length = length;

    return true;
}

bool Window_ApplyInPlace(
    float32_t *samples,
    const float32_t *coefficients,
    uint32_t length)
{
    uint32_t i;

    if ((samples == NULL) ||
        (coefficients == NULL) ||
        (length == 0U))
    {
        return false;
    }

    for (i = 0U; i < length; ++i)
    {
        samples[i] *=
            coefficients[i];
    }

    return true;
}
