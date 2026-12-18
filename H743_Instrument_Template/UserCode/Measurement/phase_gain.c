#include "phase_gain.h"

#include "app_config.h"

#include <stddef.h>

static float PhaseGain_AbsFloat(float value)
{
    if (value < 0.0f)
    {
        return -value;
    }

    return value;
}

static float PhaseGain_ClampFloat(
    float value,
    float minimum,
    float maximum)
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

static void PhaseGain_ClearResult(
    PhaseGainResult *result)
{
    result->valid = false;

    result->signal_too_small = false;
    result->clipped = false;
    result->cycle_invalid = false;
    result->frequency_mismatch = false;
    result->low_quality = false;

    result->channel1_frequency_hz = 0.0f;
    result->channel2_frequency_hz = 0.0f;
    result->frequency_difference_hz = 0.0f;

    result->gain_ratio = 0.0f;

    result->time_delay_us = 0.0f;
    result->phase_lag_degrees = 0.0f;

    result->quality = 0.0f;
}

bool PhaseGain_Calculate(
    const TimeDomainResult *channel1_time,
    const TimeDomainResult *channel2_time,
    const CycleSyncResult *channel1_cycle,
    const CycleSyncResult *channel2_cycle,
    uint32_t sample_rate_hz,
    PhaseGainResult *result)
{
    float average_frequency;
    float frequency_difference;
    float allowed_frequency_difference;

    float average_period_samples;
    float delay_samples;

    float frequency_quality;
    float cycle_quality;

    if ((channel1_time == NULL) ||
        (channel2_time == NULL) ||
        (channel1_cycle == NULL) ||
        (channel2_cycle == NULL) ||
        (result == NULL) ||
        (sample_rate_hz == 0U))
    {
        return false;
    }

    PhaseGain_ClearResult(result);

    if ((!channel1_time->valid) ||
        (!channel2_time->valid) ||
        (!channel1_cycle->valid) ||
        (!channel2_cycle->valid))
    {
        result->cycle_invalid = true;
        return true;
    }

    if (channel1_time->clipped ||
        channel2_time->clipped)
    {
        result->clipped = true;
        return true;
    }

    if ((channel1_time->rms_ac_code <
         APP_FREQ_MIN_AC_RMS_CODE) ||
        (channel2_time->rms_ac_code <
         APP_FREQ_MIN_AC_RMS_CODE))
    {
        result->signal_too_small = true;
        return true;
    }

    result->channel1_frequency_hz =
        channel1_cycle->frequency_hz;

    result->channel2_frequency_hz =
        channel2_cycle->frequency_hz;

    average_frequency =
        (channel1_cycle->frequency_hz +
         channel2_cycle->frequency_hz) *
        0.5f;

    frequency_difference =
        PhaseGain_AbsFloat(
            channel1_cycle->frequency_hz -
            channel2_cycle->frequency_hz);

    result->frequency_difference_hz =
        frequency_difference;

    allowed_frequency_difference =
        average_frequency *
        APP_PHASE_MAX_FREQ_DIFFERENCE_RATIO;

    if (allowed_frequency_difference <
        APP_PHASE_MIN_FREQ_DIFFERENCE_HZ)
    {
        allowed_frequency_difference =
            APP_PHASE_MIN_FREQ_DIFFERENCE_HZ;
    }

    if (frequency_difference >
        allowed_frequency_difference)
    {
        result->frequency_mismatch = true;
        return true;
    }

    if (channel1_time->rms_ac_volts <= 0.0f)
    {
        result->signal_too_small = true;
        return true;
    }

    result->gain_ratio =
        channel2_time->rms_ac_volts /
        channel1_time->rms_ac_volts;

    average_period_samples =
        (channel1_cycle->mean_period_samples +
         channel2_cycle->mean_period_samples) *
        0.5f;

    if (average_period_samples <= 0.0f)
    {
        result->cycle_invalid = true;
        return true;
    }

    delay_samples =
        channel2_cycle->reference_rising_edge_samples -
        channel1_cycle->reference_rising_edge_samples;

    /*
     * 将边沿时间差归一化到半个周期以内。
     */
    while (delay_samples >
           average_period_samples * 0.5f)
    {
        delay_samples -= average_period_samples;
    }

    while (delay_samples <
           -average_period_samples * 0.5f)
    {
        delay_samples += average_period_samples;
    }

    result->time_delay_us =
        delay_samples *
        1000000.0f /
        (float)sample_rate_hz;

    result->phase_lag_degrees =
        delay_samples /
        average_period_samples *
        360.0f;

    frequency_quality =
        1.0f -
        frequency_difference /
        allowed_frequency_difference;

    frequency_quality =
        PhaseGain_ClampFloat(
            frequency_quality,
            0.0f,
            1.0f);

    if (channel1_cycle->quality <
        channel2_cycle->quality)
    {
        cycle_quality =
            channel1_cycle->quality;
    }
    else
    {
        cycle_quality =
            channel2_cycle->quality;
    }

    if (frequency_quality <
        cycle_quality)
    {
        result->quality =
            frequency_quality;
    }
    else
    {
        result->quality =
            cycle_quality;
    }

    if (result->quality <
        APP_PHASE_MIN_QUALITY)
    {
        result->low_quality = true;
        return true;
    }

    result->valid = true;

    return true;
}
