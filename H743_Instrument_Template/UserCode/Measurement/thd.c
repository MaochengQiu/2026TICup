#include "thd.h"

#include "app_config.h"

#include <stddef.h>
#include <string.h>
#include <math.h>

bool THD_Calculate(
    const HarmonicAnalyzerResult *harmonics,
    THDResult *result)
{
    uint32_t order;

    float32_t harmonic_square_sum;
    float32_t fundamental_rms_volts;

    if (result == NULL)
    {
        return false;
    }

    memset(
        result,
        0,
        sizeof(*result));

    if ((harmonics == NULL) ||
        (!harmonics->valid))
    {
        result->harmonic_result_invalid = true;
        return false;
    }

    fundamental_rms_volts =
        harmonics->harmonic_rms_volts[1U];

    if (fundamental_rms_volts <
        APP_HARMONIC_MIN_FUNDAMENTAL_RMS_V)
    {
        result->fundamental_too_small = true;
        return false;
    }

    harmonic_square_sum = 0.0f;

    for (order = 2U;
         order <= harmonics->analyzed_max_order;
         ++order)
    {
        float32_t harmonic_rms;

        harmonic_rms =
            harmonics->harmonic_rms_volts[order];

        harmonic_square_sum +=
            harmonic_rms *
            harmonic_rms;
    }

    result->fundamental_rms_volts =
        fundamental_rms_volts;

    result->harmonic_total_rms_volts =
        sqrtf(harmonic_square_sum);

    result->thd_ratio =
        result->harmonic_total_rms_volts /
        fundamental_rms_volts;

    result->thd_percent =
        result->thd_ratio *
        100.0f;

    result->max_order_used =
        harmonics->analyzed_max_order;

    result->valid = true;

    return true;
}
