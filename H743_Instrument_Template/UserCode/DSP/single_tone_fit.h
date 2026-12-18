#ifndef SINGLE_TONE_FIT_H
#define SINGLE_TONE_FIT_H

#include <stdint.h>
#include <stdbool.h>

#include "arm_math.h"

/*
 * 单频正弦拟合结果。
 *
 * 拟合模型：
 *
 * x[n] =
 *     dc
 *     + a * cos(2*pi*f*n/Fs)
 *     + b * sin(2*pi*f*n/Fs)
 */
typedef struct
{
    bool valid;

    float32_t frequency_hz;

    /*
     * 拟合出的直流分量。
     */
    float32_t dc_volts;

    /*
     * 余弦和正弦系数。
     */
    float32_t cosine_coefficient;
    float32_t sine_coefficient;

    /*
     * 正弦分量峰值和RMS。
     */
    float32_t amplitude_volts;
    float32_t rms_volts;

    /*
     * 以cos为参考的相位：
     *
     * x = A*cos(wt + phase)
     */
    float32_t phase_radians;

    /*
     * 拟合分量的能量指标。
     *
     * 用于在相邻频率间搜索最佳频率。
     * 不作为物理功率直接输出。
     */
    float32_t score;

} SingleToneFitResult;

/*
 * 在指定频率上进行单频最小二乘拟合。
 *
 * samples:
 * 可以是已经去直流的数据，也可以包含少量直流。
 *
 * frequency_hz:
 * 要拟合的已知或候选频率。
 */
bool SingleToneFit_Calculate(
    const float32_t *samples,
    uint32_t sample_count,
    float32_t sample_rate_hz,
    float32_t frequency_hz,
    SingleToneFitResult *result);

#endif
