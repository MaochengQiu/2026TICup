#ifndef PHASE_GAIN_H
#define PHASE_GAIN_H

#include <stdint.h>
#include <stdbool.h>

#include "time_domain.h"
#include "cycle_sync.h"

/*
 * 双通道增益和相位测量结果。
 *
 * 通道1作为参考输入；
 * 通道2作为被测响应。
 */
typedef struct
{
    bool valid;

    bool signal_too_small;
    bool clipped;
    bool cycle_invalid;
    bool frequency_mismatch;
    bool low_quality;

    /*
     * 两路频率和频率差，单位Hz。
     */
    float channel1_frequency_hz;
    float channel2_frequency_hz;
    float frequency_difference_hz;

    /*
     * 通道2交流RMS / 通道1交流RMS。
     */
    float gain_ratio;

    /*
     * 通道2相对通道1的时间延迟，单位微秒。
     *
     * 正值：
     * ADC2比ADC1晚，即ADC2滞后。
     *
     * 负值：
     * ADC2比ADC1早，即ADC2超前。
     */
    float time_delay_us;

    /*
     * 通道2相对通道1的相位滞后，范围约为：
     *
     * -180°～+180°
     *
     * 正值表示ADC2滞后ADC1。
     */
    float phase_lag_degrees;

    /*
     * 综合质量，范围0.0～1.0。
     */
    float quality;

} PhaseGainResult;

bool PhaseGain_Calculate(
    const TimeDomainResult *channel1_time,
    const TimeDomainResult *channel2_time,
    const CycleSyncResult *channel1_cycle,
    const CycleSyncResult *channel2_cycle,
    uint32_t sample_rate_hz,
    PhaseGainResult *result);

#endif
