#ifndef FREQUENCY_H
#define FREQUENCY_H

#include <stdint.h>
#include <stdbool.h>

#include "time_domain.h"

typedef struct
{
    /*
     * valid=true表示频率结果可以使用。
     */
    bool valid;
	
		/*
		* 信号幅度或交流有效值太小，
		* 不适合进行频率测量。
		*/
		bool signal_too_small;


    /*
     * 输入参数正确，但信号周期数量不足。
     */
    bool too_few_crossings;

    /*
     * 周期间差异过大。
     */
    bool unstable;

    /*
     * 检测到的上升沿数量和周期数量。
     */
    uint32_t crossing_count;
    uint32_t period_count;

    /*
     * 平均周期，单位为采样点。
     */
    float period_samples;

    /*
     * 测量频率，单位Hz。
     */
    float frequency_hz;

    /*
     * 周期离散度：
     *
     * (最大周期 - 最小周期) / 平均周期
     */
    float period_spread_ratio;

    /*
     * 0.0～1.0。
     *
     * 越接近1，周期一致性越好。
     */
    float quality;

} FrequencyResult;

/*
 * 使用带迟滞的上升沿检测测量频率。
 *
 * samples:
 * ADC原始采样数据。
 *
 * sample_count:
 * 数据点数。
 *
 * sample_rate_hz:
 * 实际采样率。
 *
 * time_result:
 * 同一个数据块对应的时域测量结果。
 *
 * result:
 * 频率测量结果。
 *
 * 返回false只表示参数错误。
 * 信号不适合测频时，函数返回true，但result->valid=false。
 */
bool Frequency_Calculate(
    const uint16_t *samples,
    uint32_t sample_count,
    uint32_t sample_rate_hz,
    const TimeDomainResult *time_result,
    FrequencyResult *result);

#endif
