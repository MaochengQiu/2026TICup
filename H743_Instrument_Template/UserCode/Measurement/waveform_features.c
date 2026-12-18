#include "waveform_features.h"

#include "app_config.h"

#include <stddef.h>
#include <string.h>
#include <math.h>

static float32_t WaveformFeatures_MaxFloat(
    float32_t a,
    float32_t b)
{
    if (a > b)
    {
        return a;
    }

    return b;
}

static float32_t WaveformFeatures_MinFloat(
    float32_t a,
    float32_t b)
{
    if (a < b)
    {
        return a;
    }

    return b;
}

static float32_t WaveformFeatures_AbsFloat(
    float32_t value)
{
    if (value < 0.0f)
    {
        return -value;
    }

    return value;
}

bool WaveformFeatures_Calculate(
    const TimeDomainResult *time_result,
    const CycleSyncResult *cycle_result,
    const HarmonicAnalyzerResult *harmonics,
    const THDResult *thd,
    float32_t scale_v_per_code,
    WaveformFeaturesResult *result)
{
    uint32_t order;
    uint32_t max_order;

    float32_t positive_peak_code;
    float32_t negative_peak_code;

    float32_t smaller_peak;
    float32_t larger_peak;

    float32_t even_square_sum;
    float32_t odd_square_sum;

    if (result == NULL)
    {
        return false;
    }

    memset(
        result,
        0,
        sizeof(*result));

    if ((time_result == NULL) ||
        (cycle_result == NULL) ||
        (harmonics == NULL) ||
        (thd == NULL) ||
        (scale_v_per_code <= 0.0f))
    {
        result->input_invalid = true;
        return false;
    }

    result->time_invalid =
        !time_result->valid;

    result->cycle_invalid =
        !cycle_result->valid;

    result->harmonic_invalid =
        !harmonics->valid;

    result->thd_invalid =
        !thd->valid;

    if (result->time_invalid ||
        result->cycle_invalid ||
        result->harmonic_invalid ||
        result->thd_invalid)
    {
        return false;
    }

    if ((time_result->rms_ac_volts <
         APP_HARMONIC_MIN_FUNDAMENTAL_RMS_V) ||
        (harmonics->harmonic_rms_volts[1U] <
         APP_HARMONIC_MIN_FUNDAMENTAL_RMS_V))
    {
        result->signal_too_small = true;
        return false;
    }

    /*
     * 使用ADC码值与块均值计算真正的正负峰值。
     *
     * 对30%脉冲而言，正峰和负峰并不相等，
     * 因此不能简单使用Vpp/2作为峰值。
     */
    positive_peak_code =
        (float32_t)time_result->maximum_code -
        time_result->mean_code;

    negative_peak_code =
        time_result->mean_code -
        (float32_t)time_result->minimum_code;

    if (positive_peak_code < 0.0f)
    {
        positive_peak_code = 0.0f;
    }

    if (negative_peak_code < 0.0f)
    {
        negative_peak_code = 0.0f;
    }

    result->positive_peak_volts =
        positive_peak_code *
        scale_v_per_code;

    result->negative_peak_volts =
        negative_peak_code *
        scale_v_per_code;

    result->absolute_peak_volts =
        WaveformFeatures_MaxFloat(
            result->positive_peak_volts,
            result->negative_peak_volts);

    smaller_peak =
        WaveformFeatures_MinFloat(
            result->positive_peak_volts,
            result->negative_peak_volts);

    larger_peak =
        result->absolute_peak_volts;

    result->fundamental_frequency_hz =
        harmonics->fundamental_frequency_hz;

    result->dc_volts =
        time_result->dc_volts;

    result->peak_to_peak_volts =
        time_result->peak_to_peak_volts;

    result->rms_ac_volts =
        time_result->rms_ac_volts;

    result->crest_factor =
        result->absolute_peak_volts /
        result->rms_ac_volts;

    if (larger_peak > 0.0f)
    {
        result->peak_symmetry_percent =
            smaller_peak /
            larger_peak *
            100.0f;
    }

    result->duty_cycle_percent =
        cycle_result->duty_cycle_percent;

    result->duty_deviation_percent =
        WaveformFeatures_AbsFloat(
            cycle_result->duty_cycle_percent -
            50.0f);

    result->fundamental_rms_share_percent =
        harmonics->harmonic_rms_volts[1U] /
        time_result->rms_ac_volts *
        100.0f;

    max_order =
        harmonics->analyzed_max_order;

    if (max_order >
        APP_HARMONIC_MAX_ORDER)
    {
        max_order =
            APP_HARMONIC_MAX_ORDER;
    }

    result->available_harmonic_order =
        max_order;

    if (max_order >= 2U)
    {
        result->h2_percent =
            harmonics->harmonic_percent[2U];
    }

    if (max_order >= 3U)
    {
        result->h3_percent =
            harmonics->harmonic_percent[3U];
    }

    if (max_order >= 5U)
    {
        result->h5_percent =
            harmonics->harmonic_percent[5U];
    }

    even_square_sum = 0.0f;
    odd_square_sum = 0.0f;

    result->dominant_harmonic_order = 0U;
    result->dominant_harmonic_percent = 0.0f;

    for (order = 2U;
         order <= max_order;
         ++order)
    {
        float32_t harmonic_percent;

        harmonic_percent =
            harmonics->harmonic_percent[order];

        if (harmonic_percent < 0.0f)
        {
            harmonic_percent = 0.0f;
        }

        if ((order & 1U) == 0U)
        {
            even_square_sum +=
                harmonic_percent *
                harmonic_percent;
        }
        else
        {
            odd_square_sum +=
                harmonic_percent *
                harmonic_percent;
        }

        if (harmonic_percent >
            result->dominant_harmonic_percent)
        {
            result->dominant_harmonic_percent =
                harmonic_percent;

            result->dominant_harmonic_order =
                order;
        }
    }

    result->even_harmonic_rss_percent =
        sqrtf(even_square_sum);

    result->odd_harmonic_rss_percent =
        sqrtf(odd_square_sum);

    result->thd_percent =
        thd->thd_percent;

    result->valid = true;

    return true;
}
