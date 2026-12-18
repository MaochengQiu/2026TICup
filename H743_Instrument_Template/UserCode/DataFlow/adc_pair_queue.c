#include "adc_pair_queue.h"

#include "stm32h7xx.h"

void AdcPairQueue_Init(AdcPairQueue *queue)
{
    uint32_t i;

    if (queue == 0)
    {
        return;
    }

    queue->write_index = 0U;
    queue->read_index  = 0U;
    queue->count       = 0U;

    for (i = 0U; i < APP_ADC_PAIR_QUEUE_DEPTH; ++i)
    {
        queue->items[i].sequence       = 0U;
        queue->items[i].timestamp_us   = 0U;
        queue->items[i].sample_rate_hz = 0U;
        queue->items[i].sample_count   = 0U;
        queue->items[i].buffer_half    = 0U;
        queue->items[i].generation     = 0U;
        queue->items[i].overwritten    = false;
        queue->items[i].adc1_data      = 0;
        queue->items[i].adc2_data      = 0;
    }
}

bool AdcPairQueue_PushFromISR(
    AdcPairQueue *queue,
    const AdcPairBlock *block)
{
    uint32_t index;

    if ((queue == 0) || (block == 0))
    {
        return false;
    }

    if (queue->count >= APP_ADC_PAIR_QUEUE_DEPTH)
    {
        return false;
    }

    index = queue->write_index;

    queue->items[index] = *block;

    /*
     * 确保数据块内容写完之后，
     * 再更新write_index和count。
     */
    __DMB();

    queue->write_index =
        (index + 1U) % APP_ADC_PAIR_QUEUE_DEPTH;

    queue->count++;

    return true;
}

bool AdcPairQueue_Pop(
    AdcPairQueue *queue,
    AdcPairBlock *block)
{
    uint32_t primask;
    uint32_t index;

    if ((queue == 0) || (block == 0))
    {
        return false;
    }

    /*
     * count同时会被DMA ISR修改，
     * 主循环取队列时短暂关闭中断。
     */
    primask = __get_PRIMASK();
    __disable_irq();

    if (queue->count == 0U)
    {
        if (primask == 0U)
        {
            __enable_irq();
        }

        return false;
    }

    index = queue->read_index;

    *block = queue->items[index];

    queue->read_index =
        (index + 1U) % APP_ADC_PAIR_QUEUE_DEPTH;

    queue->count--;

    __DMB();

    if (primask == 0U)
    {
        __enable_irq();
    }

    return true;
}

uint32_t AdcPairQueue_Count(
    const AdcPairQueue *queue)
{
    if (queue == 0)
    {
        return 0U;
    }

    return queue->count;
}
