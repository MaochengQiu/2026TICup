#include "preprocess.h"

#include <stddef.h>
#include <string.h>
#include <math.h>

bool Preprocess_AdcToCenteredVolts(
    const uint16_t *samples,
    uint32_t sample_count,
    float32_t scale_v_per_code,
    float32_t *output_volts,
    PreprocessResult *result)
{
    uint32_t i;
    uint64_t code_sum;

    float32_t mean_code;
    float32_t maximum_absolute_volts;

    if (result == NULL)
    {
        return false;
    }

    memset(
        result,
        0,
        sizeof(*result));

    if ((samples == NULL) ||
        (output_volts == NULL) ||
        (sample_count == 0U) ||
        (scale_v_per_code <= 0.0f))
    {
        return false;
    }

    code_sum = 0ULL;

    for (i = 0U; i < sample_count; ++i)
    {
        code_sum +=
            (uint64_t)samples[i];
    }

    mean_code =
        (float32_t)(
            (double)code_sum /
            (double)sample_count);

    maximum_absolute_volts = 0.0f;

    for (i = 0U; i < sample_count; ++i)
    {
        float32_t centered_volts;
        float32_t absolute_volts;

        centered_volts =
            ((float32_t)samples[i] -
             mean_code) *
            scale_v_per_code;

        output_volts[i] =
            centered_volts;

        absolute_volts =
            fabsf(centered_volts);

        if (absolute_volts >
            maximum_absolute_volts)
        {
            maximum_absolute_volts =
                absolute_volts;
        }
    }

    result->valid = true;
    result->sample_count = sample_count;

    result->mean_code = mean_code;

    result->dc_volts =
        mean_code *
        scale_v_per_code;

    result->maximum_absolute_volts =
        maximum_absolute_volts;

    return true;
}
