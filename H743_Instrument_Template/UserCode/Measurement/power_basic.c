#include "power_basic.h"

#include "app_config.h"

#include <stddef.h>
#include <string.h>
#include <math.h>

#define POWER_BASIC_ADC_MAX_CODE \
    (65535U)

#define POWER_BASIC_RAD_TO_DEG \
    (57.2957795130823208768f)

static float32_t PowerBasic_AbsFloat(
    float32_t value)
{
    if (value < 0.0f)
    {
        return -value;
    }

    return value;
}

static float32_t PowerBasic_ClampFloat(
    float32_t value,
    float32_t minimum,
    float32_t maximum)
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

static float32_t PowerBasic_MinFloat(
    float32_t a,
    float32_t b)
{
    if (a < b)
    {
        return a;
    }

    return b;
}

bool PowerBasic_Calculate(
    const uint16_t *voltage_samples,
    const uint16_t *current_samples,
    uint32_t sample_count,
    float32_t voltage_scale_v_per_code,
    float32_t current_scale_v_per_code,
    float32_t voltage_zero_adc_v,
    float32_t current_zero_adc_v,
    float32_t voltage_gain_v_per_adc_v,
    float32_t current_gain_a_per_adc_v,
    PowerBasicResult *result)
{
    uint32_t i;

    uint64_t voltage_code_sum;
    uint64_t current_code_sum;

    uint16_t voltage_min_code;
    uint16_t voltage_max_code;
    uint16_t current_min_code;
    uint16_t current_max_code;

    float32_t voltage_mean_code;
    float32_t current_mean_code;

    float32_t voltage_mean_adc_v;
    float32_t current_mean_adc_v;

    float32_t voltage_physical;
    float32_t current_physical;

    float32_t voltage_ac;
    float32_t current_ac;

    float32_t voltage_square_sum;
    float32_t current_square_sum;
    float32_t power_sum;

    float32_t voltage_signal_quality;
    float32_t current_signal_quality;

    if (result == NULL)
    {
        return false;
    }

    memset(
        result,
        0,
        sizeof(*result));

    result->sample_count =
        sample_count;

    if ((voltage_samples == NULL) ||
        (current_samples == NULL) ||
        (sample_count < 4U) ||
        (voltage_scale_v_per_code <= 0.0f) ||
        (current_scale_v_per_code <= 0.0f) ||
        (PowerBasic_AbsFloat(
             voltage_gain_v_per_adc_v) <
         0.000001f) ||
        (PowerBasic_AbsFloat(
             current_gain_a_per_adc_v) <
         0.000001f) ||
        (APP_POWER_ADC_CLIP_MARGIN_CODES >=
         POWER_BASIC_ADC_MAX_CODE))
    {
        result->input_invalid = true;
        return false;
    }

    voltage_code_sum = 0ULL;
    current_code_sum = 0ULL;

    voltage_min_code =
        voltage_samples[0];

    voltage_max_code =
        voltage_samples[0];

    current_min_code =
        current_samples[0];

    current_max_code =
        current_samples[0];

    /*
     * 第一遍：
     *
     * 计算两路平均码和削顶状态。
     */
    for (i = 0U;
         i < sample_count;
         ++i)
    {
        uint16_t voltage_code;
        uint16_t current_code;

        voltage_code =
            voltage_samples[i];

        current_code =
            current_samples[i];

        voltage_code_sum +=
            (uint64_t)voltage_code;

        current_code_sum +=
            (uint64_t)current_code;

        if (voltage_code <
            voltage_min_code)
        {
            voltage_min_code =
                voltage_code;
        }

        if (voltage_code >
            voltage_max_code)
        {
            voltage_max_code =
                voltage_code;
        }

        if (current_code <
            current_min_code)
        {
            current_min_code =
                current_code;
        }

        if (current_code >
            current_max_code)
        {
            current_max_code =
                current_code;
        }
    }

    voltage_mean_code =
        (float32_t)(
            (double)voltage_code_sum /
            (double)sample_count);

    current_mean_code =
        (float32_t)(
            (double)current_code_sum /
            (double)sample_count);

    voltage_mean_adc_v =
        voltage_mean_code *
        voltage_scale_v_per_code;

    current_mean_adc_v =
        current_mean_code *
        current_scale_v_per_code;

    /*
     * 相对于传感器零点的直流量。
     */
    result->voltage_dc_v =
        (voltage_mean_adc_v -
         voltage_zero_adc_v) *
        voltage_gain_v_per_adc_v;

    result->current_dc_a =
        (current_mean_adc_v -
         current_zero_adc_v) *
        current_gain_a_per_adc_v;

    result->voltage_clipped =
        ((uint32_t)voltage_min_code <=
         APP_POWER_ADC_CLIP_MARGIN_CODES) ||
        ((uint32_t)voltage_max_code >=
         (POWER_BASIC_ADC_MAX_CODE -
          APP_POWER_ADC_CLIP_MARGIN_CODES));

    result->current_clipped =
        ((uint32_t)current_min_code <=
         APP_POWER_ADC_CLIP_MARGIN_CODES) ||
        ((uint32_t)current_max_code >=
         (POWER_BASIC_ADC_MAX_CODE -
          APP_POWER_ADC_CLIP_MARGIN_CODES));

    if (result->voltage_clipped ||
        result->current_clipped)
    {
        return false;
    }

    voltage_square_sum = 0.0f;
    current_square_sum = 0.0f;
    power_sum = 0.0f;

    /*
     * 第二遍：
     *
     * 先转换为物理量，再移除当前数据块均值。
     *
     * 这样1.65V模拟偏置和缓慢零点漂移不会
     * 被当作交流功率。
     */
    for (i = 0U;
         i < sample_count;
         ++i)
    {
        voltage_physical =
            (((float32_t)voltage_samples[i] *
              voltage_scale_v_per_code) -
             voltage_zero_adc_v) *
            voltage_gain_v_per_adc_v;

        current_physical =
            (((float32_t)current_samples[i] *
              current_scale_v_per_code) -
             current_zero_adc_v) *
            current_gain_a_per_adc_v;

        voltage_ac =
            voltage_physical -
            result->voltage_dc_v;

        current_ac =
            current_physical -
            result->current_dc_a;

        voltage_square_sum +=
            voltage_ac *
            voltage_ac;

        current_square_sum +=
            current_ac *
            current_ac;

        power_sum +=
            voltage_ac *
            current_ac;
    }

    result->voltage_rms_v =
        sqrtf(
            voltage_square_sum /
            (float32_t)sample_count);

    result->current_rms_a =
        sqrtf(
            current_square_sum /
            (float32_t)sample_count);

    result->active_power_w =
        power_sum /
        (float32_t)sample_count;

    if (result->voltage_rms_v <
        APP_POWER_MIN_VOLTAGE_RMS_V)
    {
        result->voltage_too_small = true;
    }

    if (result->current_rms_a <
        APP_POWER_MIN_CURRENT_RMS_A)
    {
        result->current_too_small = true;
    }

    if (result->voltage_too_small ||
        result->current_too_small)
    {
        return false;
    }

    result->apparent_power_va =
        result->voltage_rms_v *
        result->current_rms_a;

    if (!(result->apparent_power_va >
          0.0f))
    {
        result->calculation_failed = true;
        return false;
    }

    result->power_factor =
        result->active_power_w /
        result->apparent_power_va;

    result->power_factor =
        PowerBasic_ClampFloat(
            result->power_factor,
            -1.0f,
            1.0f);

    result->equivalent_phase_deg =
        acosf(
            result->power_factor) *
        POWER_BASIC_RAD_TO_DEG;

    /*
     * 输入达到最低门限10倍后，
     * 基础质量记为满值。
     */
    voltage_signal_quality =
        result->voltage_rms_v /
        (APP_POWER_MIN_VOLTAGE_RMS_V *
         10.0f);

    current_signal_quality =
        result->current_rms_a /
        (APP_POWER_MIN_CURRENT_RMS_A *
         10.0f);

    voltage_signal_quality =
        PowerBasic_ClampFloat(
            voltage_signal_quality,
            0.0f,
            1.0f);

    current_signal_quality =
        PowerBasic_ClampFloat(
            current_signal_quality,
            0.0f,
            1.0f);

    result->quality =
        PowerBasic_MinFloat(
            voltage_signal_quality,
            current_signal_quality);

    if ((result->voltage_rms_v !=
         result->voltage_rms_v) ||
        (result->current_rms_a !=
         result->current_rms_a) ||
        (result->active_power_w !=
         result->active_power_w) ||
        (result->power_factor !=
         result->power_factor))
    {
        result->calculation_failed = true;
        return false;
    }

    result->valid = true;

    return true;
}
