#ifndef PREPROCESS_H
#define PREPROCESS_H

#include <stdint.h>
#include <stdbool.h>

#include "arm_math.h"

typedef struct
{
    bool valid;

    uint32_t sample_count;

    float32_t mean_code;
    float32_t dc_volts;
    float32_t maximum_absolute_volts;

} PreprocessResult;

/*
 * ADC原始码转换为去直流后的电压序列。
 *
 * output_volts[i] =
 *     (samples[i] - mean_code) *
 *     scale_v_per_code
 */
bool Preprocess_AdcToCenteredVolts(
    const uint16_t *samples,
    uint32_t sample_count,
    float32_t scale_v_per_code,
    float32_t *output_volts,
    PreprocessResult *result);

#endif
