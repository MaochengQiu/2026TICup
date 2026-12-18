#ifndef ADC_PAIR_QUEUE_H
#define ADC_PAIR_QUEUE_H

#include <stdint.h>
#include <stdbool.h>

#include "app_config.h"
#include "instrument_types.h"

typedef struct
{
    volatile uint32_t write_index;
    volatile uint32_t read_index;
    volatile uint32_t count;

    AdcPairBlock items[APP_ADC_PAIR_QUEUE_DEPTH];

} AdcPairQueue;

void AdcPairQueue_Init(AdcPairQueue *queue);

/*
 * 只能在DMA中断回调中调用。
 */
bool AdcPairQueue_PushFromISR(
    AdcPairQueue *queue,
    const AdcPairBlock *block);

/*
 * 只能在主循环中调用。
 */
bool AdcPairQueue_Pop(
    AdcPairQueue *queue,
    AdcPairBlock *block);

uint32_t AdcPairQueue_Count(
    const AdcPairQueue *queue);

#endif
