#ifndef TIME_DOMAIN_H
#define TIME_DOMAIN_H

#include <stdint.h>
#include <stdbool.h>

typedef struct
{
    bool valid;

    uint32_t sample_count;

    uint16_t minimum_code;
    uint16_t maximum_code;
    uint16_t peak_to_peak_code;

    float mean_code;
    float rms_total_code;
    float rms_ac_code;

    float dc_volts;
    float peak_to_peak_volts;
    float rms_total_volts;
    float rms_ac_volts;

    bool clipped_low;
    bool clipped_high;
    bool clipped;
    bool too_small;

} TimeDomainResult;

/*
 * 对一个ADC原始数据块计算基础时域参数。
 *
 * scale_v_per_code:
 * 每个ADC码对应的输入电压。
 */
bool TimeDomain_Calculate(
    const uint16_t *samples,
    uint32_t sample_count,
    float scale_v_per_code,
    TimeDomainResult *result);

#endif
