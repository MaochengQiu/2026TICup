#ifndef WAVE_TABLE_H
#define WAVE_TABLE_H

#include <stdint.h>
#include <stdbool.h>

/*
 * 生成12位右对齐正弦波DAC码表。
 */
bool WaveTable_GenerateSine12(
    uint32_t *output,
    uint32_t sample_count,
    float reference_voltage_v,
    float amplitude_vpp,
    float offset_v);

/*
 * 生成12位右对齐三角波DAC码表。
 *
 * 波形从中点开始上升：
 *
 * 中点 -> 最高点 -> 中点 -> 最低点 -> 中点
 */
bool WaveTable_GenerateTriangle12(
    uint32_t *output,
    uint32_t sample_count,
    float reference_voltage_v,
    float amplitude_vpp,
    float offset_v);

/*
 * 生成12位右对齐方波DAC码表。
 *
 * duty_cycle_percent:
 * 高电平占整个周期的百分比。
 *
 * 100点波表时，占空比分辨率约为1%。
 */
bool WaveTable_GenerateSquare12(
    uint32_t *output,
    uint32_t sample_count,
    float reference_voltage_v,
    float amplitude_vpp,
    float offset_v,
    float duty_cycle_percent);

#endif
