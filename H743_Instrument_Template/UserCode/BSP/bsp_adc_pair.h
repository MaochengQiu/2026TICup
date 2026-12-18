#ifndef BSP_ADC_PAIR_H
#define BSP_ADC_PAIR_H

#include <stdint.h>
#include <stdbool.h>

#include "instrument_types.h"

/*
 * 初始化软件状态和TIM2采样率。
 * 不会启动ADC和DMA。
 */
bool BSP_ADCPair_Init(void);

/*
 * 启动顺序：
 *
 * ADC1校准
 * ADC2校准
 * ADC1 DMA启动
 * ADC2 DMA启动
 * TIM2启动
 */
bool BSP_ADCPair_Start(void);

/*
 * 停止顺序：
 *
 * TIM2停止
 * ADC1 DMA停止
 * ADC2 DMA停止
 */
void BSP_ADCPair_Stop(void);

/*
 * 设置TIM2产生的采样率。
 *
 * 当前要求采样率必须能够由1 MHz定时器基准整除。
 */
bool BSP_ADCPair_SetSampleRate(
    uint32_t sample_rate_hz);

uint32_t BSP_ADCPair_GetSampleRate(void);

/*
 * 主循环获取一对ADC数据块。
 *
 * 函数内部会完成D-Cache Invalidate。
 */
bool BSP_ADCPair_PopBlock(
    AdcPairBlock *block);

/*
 * 主循环处理完数据块后必须调用。
 */
void BSP_ADCPair_ReleaseBlock(
    const AdcPairBlock *block);

/* 诊断统计 */

uint32_t BSP_ADCPair_GetDroppedBlocks(void);
uint32_t BSP_ADCPair_GetPairMismatchCount(void);
uint32_t BSP_ADCPair_GetDmaErrorCount(void);
uint32_t BSP_ADCPair_GetQueueCount(void);

#endif
