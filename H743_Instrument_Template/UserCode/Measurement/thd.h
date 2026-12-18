#ifndef THD_H
#define THD_H

#include <stdint.h>
#include <stdbool.h>

#include "arm_math.h"
#include "harmonic_analyzer.h"

typedef struct
{
    bool valid;

    bool harmonic_result_invalid;
    bool fundamental_too_small;

    uint32_t max_order_used;

    float32_t fundamental_rms_volts;
    float32_t harmonic_total_rms_volts;

    float32_t thd_ratio;
    float32_t thd_percent;

} THDResult;

/*
 * 计算：
 *
 * THD =
 * sqrt(V2^2 + V3^2 + ... + Vn^2) / V1
 *
 * 这里的V均为RMS。
 */
bool THD_Calculate(
    const HarmonicAnalyzerResult *harmonics,
    THDResult *result);

#endif
