#ifndef SINGLE_DFT_H
#define SINGLE_DFT_H

#include <stdint.h>
#include <stdbool.h>

#include "arm_math.h"

typedef struct
{
    bool valid;

    float32_t frequency_hz;

    /*
     * 窗函数加权后的复数投影结果。
     */
    float32_t real_part;
    float32_t imaginary_part;

    /*
     * 正弦峰值和RMS。
     */
    float32_t amplitude_peak_volts;
    float32_t amplitude_rms_volts;

    /*
     * 以cos为参考的相位。
     */
    float32_t phase_radians;

} SingleDFTResult;

/*
 * 在指定的任意频率处计算精确DFT。
 *
 * samples:
 * 已经去直流的电压数据。
 *
 * window:
 * 窗函数系数，本阶段使用Hann窗。
 *
 * window_coherent_gain:
 * 窗函数相干增益。
 */
bool SingleDFT_Calculate(
    const float32_t *samples,
    const float32_t *window,
    uint32_t sample_count,
    float32_t sample_rate_hz,
    float32_t frequency_hz,
    float32_t window_coherent_gain,
    SingleDFTResult *result);

#endif
