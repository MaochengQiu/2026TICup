#ifndef WINDOW_H
#define WINDOW_H

#include <stdint.h>
#include <stdbool.h>

#include "arm_math.h"

typedef struct
{
    bool valid;

    uint32_t length;

    /*
     * 幅值恢复使用。
     *
     * 1024点对称Hann窗约为0.499512。
     */
    float32_t coherent_gain;

    /*
     * 后续计算噪声和THD+N时使用。
     */
    float32_t rms_gain;

} WindowInfo;

/*
 * 生成对称Hann窗：
 *
 * w[n] =
 * 0.5 - 0.5*cos(2*pi*n/(N-1))
 */
bool Window_GenerateHann(
    float32_t *coefficients,
    uint32_t length,
    WindowInfo *info);

/*
 * 原地加窗：
 *
 * samples[i] *= coefficients[i]
 */
bool Window_ApplyInPlace(
    float32_t *samples,
    const float32_t *coefficients,
    uint32_t length);

#endif
