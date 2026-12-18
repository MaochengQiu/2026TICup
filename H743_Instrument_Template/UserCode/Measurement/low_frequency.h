#ifndef LOW_FREQUENCY_H
#define LOW_FREQUENCY_H

#include <stdint.h>
#include <stdbool.h>

#include "app_config.h"
#include "time_domain.h"
#include "frequency.h"

/*
 * 跨数据块低频测量器。
 *
 * 输入：
 * 100 kS/s ADC原始数据。
 *
 * 内部处理：
 * 每10个原始点求平均，得到10 kS/s低频数据。
 *
 * 测量窗口：
 * 4096个低频点，对应409.6 ms。
 */
typedef struct
{
    /*
     * 原始数据抽取累加器。
     */
    uint32_t accumulator;
    uint32_t accumulator_count;

    /*
     * 当前4096点窗口写入位置。
     */
    uint32_t window_index;

    /*
     * 已完成的低频窗口数量。
     */
    uint32_t window_sequence;

    /*
     * 抽取后的采样率，当前为10000 S/s。
     */
    uint32_t output_sample_rate_hz;

    /*
     * ADC码到电压的换算比例。
     */
    float scale_v_per_code;

    /*
     * 是否保存着一个有效的低频测量结果。
     */
    bool has_result;

    /*
     * 连续不合格窗口数量。
     *
     * 单个偶发坏窗口不会立即清除之前的好结果。
     */
    uint32_t bad_window_count;

    /*
     * 低频测量窗口。
     *
     * 4096 × 2字节 = 8192字节。
     */
    uint16_t samples[
        APP_LOW_FREQ_WINDOW_SAMPLES];

    /*
     * 最近一次被接受的时域和频率结果。
     */
    TimeDomainResult time_result;
    FrequencyResult frequency_result;

} LowFrequencyEstimator;

/*
 * 初始化低频测量器。
 */
bool LowFrequency_Init(
    LowFrequencyEstimator *estimator,
    float scale_v_per_code);

/*
 * 输入一个ADC数据块。
 *
 * 返回true：
 * 本次调用期间完成了一个4096点低频窗口。
 *
 * 返回false：
 * 尚未累计满一个完整低频窗口。
 *
 * 注意：
 * 返回true不等于本次结果一定有效，
 * 只表示一个窗口已经完成并经过判断。
 */
bool LowFrequency_PushBlock(
    LowFrequencyEstimator *estimator,
    const uint16_t *samples,
    uint32_t sample_count);

/*
 * 是否保存着一个有效的低频结果。
 */
bool LowFrequency_HasResult(
    const LowFrequencyEstimator *estimator);

/*
 * 获取最近一次有效低频结果。
 *
 * 没有有效结果时返回NULL。
 */
const FrequencyResult *LowFrequency_GetResult(
    const LowFrequencyEstimator *estimator);

/*
 * 获取已经完成的低频窗口数量。
 */
uint32_t LowFrequency_GetWindowSequence(
    const LowFrequencyEstimator *estimator);

#endif
