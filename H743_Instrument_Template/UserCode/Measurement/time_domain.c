#include "time_domain.h"

#include "app_config.h"

#include <math.h>
#include <stddef.h>

bool TimeDomain_Calculate(
    const uint16_t *samples,
    uint32_t sample_count,
    float scale_v_per_code,
    TimeDomainResult *result)
{
    uint32_t i;

    uint16_t minimum_code;
    uint16_t maximum_code;

    uint64_t sum;
    uint64_t sum_of_squares;
		uint64_t variance_numerator;
	
    float mean_code;
    float mean_square_code;
    float variance_code;

    if ((samples == NULL) ||
        (result == NULL) ||
        (sample_count == 0U) ||
        (scale_v_per_code <= 0.0f))
    {
        return false;
    }

    minimum_code = 0xFFFFU;
    maximum_code = 0U;

    sum = 0ULL;
    sum_of_squares = 0ULL;

    for (i = 0U; i < sample_count; ++i)
    {
        uint32_t value;

        value = samples[i];

        if (value < minimum_code)
        {
            minimum_code = (uint16_t)value;
        }

        if (value > maximum_code)
        {
            maximum_code = (uint16_t)value;
        }

        sum += value;

        sum_of_squares +=
            (uint64_t)value * (uint64_t)value;
    }

    mean_code =
        (float)sum / (float)sample_count;

    mean_square_code =
        (float)sum_of_squares /
        (float)sample_count;

    /*
     * E[(x-mean)^2] = E[x^2] - mean^2
     */
/*
 * 方差：
 *
 * E[x2] - E[x]2
 *
 * 等价于：
 *
 * (sum_of_squares * N - sum2) / N2
 *
 * 先使用uint64_t计算差值，可以避免大直流背景下
 * 两个大浮点数相减造成的精度损失。
 *
 * 当前N=1024，计算范围不会超过uint64_t。
 */
variance_numerator =
    sum_of_squares * (uint64_t)sample_count -
    sum * sum;

variance_code =
    (float)variance_numerator /
    ((float)sample_count *
     (float)sample_count);


    result->valid = true;
    result->sample_count = sample_count;

    result->minimum_code = minimum_code;
    result->maximum_code = maximum_code;

    result->peak_to_peak_code =
        (uint16_t)(maximum_code - minimum_code);

    result->mean_code = mean_code;

    result->rms_total_code =
        sqrtf(mean_square_code);

    result->rms_ac_code =
        sqrtf(variance_code);

    result->dc_volts =
        mean_code * scale_v_per_code;

    result->peak_to_peak_volts =
        (float)result->peak_to_peak_code *
        scale_v_per_code;

    result->rms_total_volts =
        result->rms_total_code *
        scale_v_per_code;

    result->rms_ac_volts =
        result->rms_ac_code *
        scale_v_per_code;

    result->clipped_low =
        (minimum_code <= APP_ADC_CLIP_LOW_CODE);

    result->clipped_high =
        (maximum_code >= APP_ADC_CLIP_HIGH_CODE);

    result->clipped =
        result->clipped_low ||
        result->clipped_high;

    result->too_small =
        (result->peak_to_peak_code <
         APP_ADC_TOO_SMALL_PP_CODE);

    return true;
}
