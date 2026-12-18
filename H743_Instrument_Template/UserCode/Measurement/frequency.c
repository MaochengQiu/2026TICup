#include "frequency.h"

#include "app_config.h"

#include <stddef.h>

static float Frequency_ClampFloat(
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

static void Frequency_ClearResult(
    FrequencyResult *result)
{
    result->valid = false;
		result->signal_too_small = false;
    result->too_few_crossings = false;
    result->unstable = false;

    result->crossing_count = 0U;
    result->period_count = 0U;

    result->period_samples = 0.0f;
    result->frequency_hz = 0.0f;
    result->period_spread_ratio = 0.0f;
    result->quality = 0.0f;
}

bool Frequency_Calculate(
    const uint16_t *samples,
    uint32_t sample_count,
    uint32_t sample_rate_hz,
    const TimeDomainResult *time_result,
    FrequencyResult *result)
{
    float crossings[APP_FREQ_MAX_CROSSINGS];

    uint32_t i;
    uint32_t crossing_count;
    uint32_t period_count;

    float center;
    float hysteresis;
    float threshold_low;
    float threshold_high;

    bool rising_armed;

    float period_sum;
    float period_minimum;
    float period_maximum;
    float period_average;
    float period_spread;
	float maximum_period_spread_ratio;


    if ((samples == NULL) ||
        (time_result == NULL) ||
        (result == NULL) ||
        (sample_count < 4U) ||
        (sample_rate_hz == 0U))
    {
        return false;
    }

    Frequency_ClearResult(result);

		/*
 * 高速单块测频使用原来的8%周期离散度门限。
 *
 * 低频跨块数据的采样率为10 kS/s，
 * 使用单独的20%周期离散度门限。
 */
maximum_period_spread_ratio =
    APP_FREQ_MAX_PERIOD_SPREAD_RATIO;

if (sample_rate_hz ==
    APP_LOW_FREQ_SAMPLE_RATE_HZ)
{
    maximum_period_spread_ratio =
        APP_LOW_FREQ_MAX_PERIOD_SPREAD_RATIO;
}

		
    /*
     * 信号幅度门限。
     *
     * 直流节点上的少量尖峰不应该被识别成频率。
     */
    if ((time_result->peak_to_peak_code <
         APP_FREQ_MIN_PP_CODE) ||
        (time_result->rms_ac_code <
         APP_FREQ_MIN_AC_RMS_CODE))
    {
				result->signal_too_small = true;
        return true;
    }

    center = time_result->mean_code;

    hysteresis =
        (float)time_result->peak_to_peak_code *
        APP_FREQ_HYSTERESIS_RATIO;

    if (hysteresis <
        APP_FREQ_MIN_HYSTERESIS_CODE)
    {
        hysteresis =
            APP_FREQ_MIN_HYSTERESIS_CODE;
    }

    threshold_low = center - hysteresis;
    threshold_high = center + hysteresis;

    threshold_low =
        Frequency_ClampFloat(
            threshold_low,
            0.0f,
            65535.0f);

    threshold_high =
        Frequency_ClampFloat(
            threshold_high,
            0.0f,
            65535.0f);

    crossing_count = 0U;
    rising_armed = false;

    /*
     * 带迟滞的上升沿检测：
     *
     * 1. 信号先下降至low阈值以下，进入armed状态。
     * 2. 随后越过high阈值，确认一次上升沿。
     * 3. 必须再次下降至low阈值以下，才能检测下一次。
     */
    for (i = 1U; i < sample_count; ++i)
    {
        float previous;
        float current;

        previous = (float)samples[i - 1U];
        current = (float)samples[i];

        if (!rising_armed)
        {
            if (current <= threshold_low)
            {
                rising_armed = true;
            }

            continue;
        }

        if ((previous < threshold_high) &&
            (current >= threshold_high))
        {
            float difference;
            float fraction;
            float crossing_position;

            difference = current - previous;

            if (difference <= 0.0f)
            {
                continue;
            }

            /*
             * 在线性假设下估计阈值交点。
             *
             * 比直接使用整数采样点位置拥有更好的频率精度。
             */
            fraction =
                (threshold_high - previous) /
                difference;

            fraction =
                Frequency_ClampFloat(
                    fraction,
                    0.0f,
                    1.0f);

            crossing_position =
                (float)(i - 1U) + fraction;

            if (crossing_count <
                APP_FREQ_MAX_CROSSINGS)
            {
                crossings[crossing_count] =
                    crossing_position;

                crossing_count++;
            }

            rising_armed = false;
        }
    }

    result->crossing_count = crossing_count;

    if (crossing_count <
        APP_FREQ_MIN_CROSSINGS)
    {
        result->too_few_crossings = true;
        return true;
    }

    period_count = crossing_count - 1U;

    period_sum = 0.0f;
    period_minimum = 1.0e30f;
    period_maximum = 0.0f;

    for (i = 0U; i < period_count; ++i)
    {
        float period;

        period =
            crossings[i + 1U] -
            crossings[i];

        /*
         * 周期太短意味着频率接近或超过可靠上限。
         */
        if (period <
            APP_FREQ_MIN_PERIOD_SAMPLES)
        {
            result->unstable = true;
            return true;
        }

        period_sum += period;

        if (period < period_minimum)
        {
            period_minimum = period;
        }

        if (period > period_maximum)
        {
            period_maximum = period;
        }
    }

    period_average =
        period_sum / (float)period_count;

    if (period_average <= 0.0f)
    {
        result->unstable = true;
        return true;
    }

    period_spread =
        (period_maximum - period_minimum) /
        period_average;

    result->period_count = period_count;
    result->period_samples = period_average;
    result->period_spread_ratio = period_spread;

if (period_spread >
    maximum_period_spread_ratio)
    {
        result->unstable = true;
        return true;
    }

    result->frequency_hz =
        (float)sample_rate_hz /
        period_average;

result->quality =
    1.0f -
    (period_spread /
     maximum_period_spread_ratio);


    result->quality =
        Frequency_ClampFloat(
            result->quality,
            0.0f,
            1.0f);

    result->valid = true;

    return true;
}
