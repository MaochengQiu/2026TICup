#ifndef POWER_BASIC_H
#define POWER_BASIC_H

#include <stdint.h>
#include <stdbool.h>

#include "arm_math.h"

typedef struct
{
    bool valid;

    bool input_invalid;
    bool voltage_too_small;
    bool current_too_small;
    bool voltage_clipped;
    bool current_clipped;
    bool calculation_failed;

    uint32_t sample_count;

    /*
     * 相对于传感器零点的直流分量。
     */
    float32_t voltage_dc_v;
    float32_t current_dc_a;

    /*
     * 去除块均值后的交流RMS。
     */
    float32_t voltage_rms_v;
    float32_t current_rms_a;

    /*
     * 有功功率：
     *
     * P = mean(v[n] * i[n])
     */
    float32_t active_power_w;

    /*
     * 视在功率：
     *
     * S = Urms * Irms
     */
    float32_t apparent_power_va;

    /*
     * 功率因数：
     *
     * PF = P / S
     *
     * 范围-1～+1。
     */
    float32_t power_factor;

    /*
     * 根据PF计算的等效功率角，范围0～180度。
     *
     * 第一版不区分超前和滞后方向。
     */
    float32_t equivalent_phase_deg;

    /*
     * 基于输入幅值余量的基础质量，范围0～1。
     */
    float32_t quality;

} PowerBasicResult;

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
    PowerBasicResult *result);

#endif
