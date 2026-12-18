#ifndef CYCLE_SYNC_H
#define CYCLE_SYNC_H

#include <stdint.h>
#include <stdbool.h>

#include "time_domain.h"

/*
 * 周期同步和占空比测量结果。
 */
typedef struct
{
    /*
     * valid=true时，周期、占空比和脉宽结果可以使用。
     */
    bool valid;

    /*
     * 信号峰峰值或交流RMS过小。
     */
    bool signal_too_small;

    /*
     * 没有找到足够数量的完整周期。
     */
    bool too_few_edges;

    /*
     * 周期或占空比离散程度过大。
     */
    bool unstable;

    /*
     * 检测到的上升沿和下降沿数量。
     */
    uint32_t rising_edge_count;
    uint32_t falling_edge_count;

    /*
     * 成功配对的完整周期数量。
     */
    uint32_t complete_cycle_count;
/*
 * 当前数据块的参考上升沿位置，单位为采样点。
 *
 * 该位置由多个上升沿共同估计，
 * 用于双通道相位差计算。
 */
float reference_rising_edge_samples;

    /*
     * 平均周期，单位为采样点。
     */
    float mean_period_samples;

    /*
     * 根据周期得到的频率。
     */
    float frequency_hz;

    /*
     * 平均占空比，单位为百分比。
     *
     * 例如50%表示为50.0f。
     */
    float duty_cycle_percent;

    /*
     * 平均高电平和低电平时间，单位为微秒。
     */
    float high_time_us;
    float low_time_us;

    /*
     * 周期离散度：
     *
     * (最大周期 - 最小周期) / 平均周期
     */
    float period_spread_ratio;

    /*
     * 占空比最大值与最小值之差，
     * 单位为百分点。
     */
    float duty_spread_percent;

    /*
     * 综合质量，范围0.0～1.0。
     */
    float quality;

} CycleSyncResult;

/*
 * 提取完整周期、占空比和高低电平时间。
 *
 * samples:
 * ADC原始采样数组。
 *
 * sample_count:
 * 采样点数量。
 *
 * sample_rate_hz:
 * 实际采样率。
 *
 * time_result:
 * 同一数据块的时域计算结果。
 *
 * result:
 * 输出结果。
 *
 * 返回false：
 * 输入参数错误。
 *
 * 返回true但result->valid=false：
 * 参数正确，但信号不足以完成周期同步。
 */
bool CycleSync_Calculate(
    const uint16_t *samples,
    uint32_t sample_count,
    uint32_t sample_rate_hz,
    const TimeDomainResult *time_result,
    CycleSyncResult *result);

#endif
