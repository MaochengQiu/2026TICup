#include "cycle_sync.h"

#include "app_config.h"

#include <stddef.h>

/*
 * 当前施密特状态。
 */
typedef enum
{
    CYCLE_LEVEL_UNKNOWN = 0,
    CYCLE_LEVEL_LOW,
    CYCLE_LEVEL_HIGH

} CycleLevel;

static float CycleSync_ClampFloat(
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

static void CycleSync_ClearResult(
    CycleSyncResult *result)
{
    result->valid = false;

    result->signal_too_small = false;
    result->too_few_edges = false;
    result->unstable = false;

    result->rising_edge_count = 0U;
    result->falling_edge_count = 0U;
    result->complete_cycle_count = 0U;
	
	result->reference_rising_edge_samples = 0.0f;

    result->mean_period_samples = 0.0f;
    result->frequency_hz = 0.0f;

    result->duty_cycle_percent = 0.0f;
    result->high_time_us = 0.0f;
    result->low_time_us = 0.0f;

    result->period_spread_ratio = 0.0f;
    result->duty_spread_percent = 0.0f;

    result->quality = 0.0f;
}

bool CycleSync_Calculate(
    const uint16_t *samples,
    uint32_t sample_count,
    uint32_t sample_rate_hz,
    const TimeDomainResult *time_result,
    CycleSyncResult *result)
{
    float rising_edges[APP_CYCLE_MAX_EDGES];
    float falling_edges[APP_CYCLE_MAX_EDGES];

    uint32_t rising_count;
    uint32_t falling_count;

    uint32_t complete_cycle_count;
    uint32_t falling_index;

    uint32_t i;

    float center;
    float hysteresis;
    float threshold_low;
    float threshold_high;

    CycleLevel level;

    float period_sum;
    float period_minimum;
    float period_maximum;

    float high_sum;
    float low_sum;

    float duty_sum;
    float duty_minimum;
    float duty_maximum;

    float mean_period;
    float mean_high;
    float mean_low;
    float mean_duty;

    float period_spread;
    float duty_spread;

    float period_quality;
    float duty_quality;
float reference_edge_sum;

    if ((samples == NULL) ||
        (time_result == NULL) ||
        (result == NULL) ||
        (sample_count < 4U) ||
        (sample_rate_hz == 0U))
    {
        return false;
    }

    CycleSync_ClearResult(result);

    /*
     * 信号幅度门限与频率模块保持一致。
     */
    if ((time_result->peak_to_peak_code <
         APP_FREQ_MIN_PP_CODE) ||
        (time_result->rms_ac_code <
         APP_FREQ_MIN_AC_RMS_CODE))
    {
        result->signal_too_small = true;
        return true;
    }

		/*
		 * 占空比测量必须使用高低电平的中点。
		 *
		 * 不能使用mean_code：
		 * 非50%占空比方波的平均值会向高电平或低电平偏移，
		 * 从而造成占空比系统误差。
		 */
		center =
				((float)time_result->minimum_code +
				 (float)time_result->maximum_code) *
				0.5f;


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
        CycleSync_ClampFloat(
            threshold_low,
            0.0f,
            65535.0f);

    threshold_high =
        CycleSync_ClampFloat(
            threshold_high,
            0.0f,
            65535.0f);

    rising_count = 0U;
    falling_count = 0U;

    /*
     * 根据第一个采样点确定初始状态。
     *
     * 落在迟滞区内时，先保持UNKNOWN，
     * 等后续样本明确进入高区或低区。
     */
    if ((float)samples[0] <= threshold_low)
    {
        level = CYCLE_LEVEL_LOW;
    }
    else if ((float)samples[0] >= threshold_high)
    {
        level = CYCLE_LEVEL_HIGH;
    }
    else
    {
        level = CYCLE_LEVEL_UNKNOWN;
    }

    /*
     * 带迟滞的双边沿检测。
     */
    for (i = 1U; i < sample_count; ++i)
    {
        float previous;
        float current;

        previous = (float)samples[i - 1U];
        current = (float)samples[i];

        if (level == CYCLE_LEVEL_UNKNOWN)
        {
            if (current <= threshold_low)
            {
                level = CYCLE_LEVEL_LOW;
            }
            else if (current >= threshold_high)
            {
                level = CYCLE_LEVEL_HIGH;
            }

            continue;
        }

        /*
         * 当前处于低状态，等待上升穿越high阈值。
         */
        if (level == CYCLE_LEVEL_LOW)
        {
            if ((previous < threshold_high) &&
                (current >= threshold_high))
            {
                float difference;
                float fraction;
                float crossing_position;

                difference = current - previous;

                if (difference > 0.0f)
                {
                    fraction =
                        (threshold_high - previous) /
                        difference;

                    fraction =
                        CycleSync_ClampFloat(
                            fraction,
                            0.0f,
                            1.0f);

                    crossing_position =
                        (float)(i - 1U) +
                        fraction;

                    if (rising_count <
                        APP_CYCLE_MAX_EDGES)
                    {
                        rising_edges[rising_count] =
                            crossing_position;

                        rising_count++;
                    }
                }

                level = CYCLE_LEVEL_HIGH;
            }

            continue;
        }

        /*
         * 当前处于高状态，等待下降穿越low阈值。
         */
        if (level == CYCLE_LEVEL_HIGH)
        {
            if ((previous > threshold_low) &&
                (current <= threshold_low))
            {
                float difference;
                float fraction;
                float crossing_position;

                difference = previous - current;

                if (difference > 0.0f)
                {
                    fraction =
                        (previous - threshold_low) /
                        difference;

                    fraction =
                        CycleSync_ClampFloat(
                            fraction,
                            0.0f,
                            1.0f);

                    crossing_position =
                        (float)(i - 1U) +
                        fraction;

                    if (falling_count <
                        APP_CYCLE_MAX_EDGES)
                    {
                        falling_edges[falling_count] =
                            crossing_position;

                        falling_count++;
                    }
                }

                level = CYCLE_LEVEL_LOW;
            }
        }
    }

    result->rising_edge_count = rising_count;
    result->falling_edge_count = falling_count;

    /*
     * 至少要有两个上升沿才能形成一个周期。
     */
    if (rising_count < 2U)
    {
        result->too_few_edges = true;
        return true;
    }

    period_sum = 0.0f;
    period_minimum = 1.0e30f;
    period_maximum = 0.0f;

    high_sum = 0.0f;
    low_sum = 0.0f;

    duty_sum = 0.0f;
    duty_minimum = 1.0e30f;
    duty_maximum = 0.0f;

    complete_cycle_count = 0U;
    falling_index = 0U;

    /*
     * 使用：
     *
     * 上升沿[i]
     *      ↓
     * 下降沿
     *      ↓
     * 上升沿[i+1]
     *
     * 构成一个完整周期。
     */
    for (i = 0U; (i + 1U) < rising_count; ++i)
    {
        float period;
        float high_samples;
        float low_samples;
        float duty_percent;

        /*
         * 跳过位于当前上升沿之前的下降沿。
         */
        while ((falling_index < falling_count) &&
               (falling_edges[falling_index] <=
                rising_edges[i]))
        {
            falling_index++;
        }

        if (falling_index >= falling_count)
        {
            break;
        }

        /*
         * 当前两个上升沿之间没有下降沿，
         * 不能形成完整周期。
         */
        if (falling_edges[falling_index] >=
            rising_edges[i + 1U])
        {
            continue;
        }

        period =
            rising_edges[i + 1U] -
            rising_edges[i];

        high_samples =
            falling_edges[falling_index] -
            rising_edges[i];

        low_samples =
            rising_edges[i + 1U] -
            falling_edges[falling_index];

        falling_index++;

        if ((period <= 0.0f) ||
            (high_samples <= 0.0f) ||
            (low_samples <= 0.0f))
        {
            continue;
        }

        /*
         * 周期过短，接近或超过可靠频率上限。
         */
        if (period <
            APP_FREQ_MIN_PERIOD_SAMPLES)
        {
            result->unstable = true;
            return true;
        }

        duty_percent =
            high_samples /
            period *
            100.0f;

        period_sum += period;
        high_sum += high_samples;
        low_sum += low_samples;
        duty_sum += duty_percent;

        if (period < period_minimum)
        {
            period_minimum = period;
        }

        if (period > period_maximum)
        {
            period_maximum = period;
        }

        if (duty_percent < duty_minimum)
        {
            duty_minimum = duty_percent;
        }

        if (duty_percent > duty_maximum)
        {
            duty_maximum = duty_percent;
        }

        complete_cycle_count++;
    }

    result->complete_cycle_count =
        complete_cycle_count;

    if (complete_cycle_count <
        APP_CYCLE_MIN_COMPLETE_CYCLES)
    {
        result->too_few_edges = true;
        return true;
    }

    mean_period =
        period_sum /
        (float)complete_cycle_count;

    mean_high =
        high_sum /
        (float)complete_cycle_count;

    mean_low =
        low_sum /
        (float)complete_cycle_count;

    mean_duty =
        duty_sum /
        (float)complete_cycle_count;

    if (mean_period <= 0.0f)
    {
        result->unstable = true;
        return true;
    }

    period_spread =
        (period_maximum - period_minimum) /
        mean_period;

    duty_spread =
        duty_maximum -
        duty_minimum;

			/*
			 * 使用全部已检测上升沿估计统一的参考边沿。
			 *
			 * rising_edges[i]理论上约等于：
			 * reference + i × mean_period
			 *
			 * 对所有边沿求平均，可以比直接使用第一个边沿
			 * 更好地抑制采样抖动。
			 */
			reference_edge_sum = 0.0f;

			for (i = 0U; i < rising_count; ++i)
			{
					reference_edge_sum +=
							rising_edges[i] -
							(float)i * mean_period;
			}

			result->reference_rising_edge_samples =
					reference_edge_sum /
					(float)rising_count;

		
    result->mean_period_samples =
        mean_period;

    result->frequency_hz =
        (float)sample_rate_hz /
        mean_period;

    result->duty_cycle_percent =
        mean_duty;

    result->high_time_us =
        mean_high *
        1000000.0f /
        (float)sample_rate_hz;

    result->low_time_us =
        mean_low *
        1000000.0f /
        (float)sample_rate_hz;

    result->period_spread_ratio =
        period_spread;

    result->duty_spread_percent =
        duty_spread;

    if ((period_spread >
         APP_CYCLE_MAX_PERIOD_SPREAD_RATIO) ||
        (duty_spread >
         APP_CYCLE_MAX_DUTY_SPREAD_PERCENT))
    {
        result->unstable = true;
        return true;
    }

    period_quality =
        1.0f -
        period_spread /
        APP_CYCLE_MAX_PERIOD_SPREAD_RATIO;

    duty_quality =
        1.0f -
        duty_spread /
        APP_CYCLE_MAX_DUTY_SPREAD_PERCENT;

    period_quality =
        CycleSync_ClampFloat(
            period_quality,
            0.0f,
            1.0f);

    duty_quality =
        CycleSync_ClampFloat(
            duty_quality,
            0.0f,
            1.0f);

    /*
     * 综合质量取较差的一项。
     */
    if (period_quality < duty_quality)
    {
        result->quality = period_quality;
    }
    else
    {
        result->quality = duty_quality;
    }

    result->valid = true;

    return true;
}
