#include "bsp_adc_pair.h"

#include "app_config.h"
#include "board_config.h"
#include "adc_pair_queue.h"
#include "bsp_time.h"

#include "adc.h"
#include "tim.h"

#include "stm32h7xx_hal.h"
#include "stm32h7xx.h"

/*
 * 当前工程使用Keil MDK 5 / ARM Compiler 5。
 *
 * ADC1 DMA缓冲固定放到：
 * 0x30000000
 *
 * ADC2 DMA缓冲固定放到：
 * 0x30001000
 *
 * 两个数组都位于D2 SRAM，避免放入DTCM。
 */
#if defined(__CC_ARM)

__attribute__(
    (at(APP_ADC1_DMA_BUFFER_ADDRESS),
     aligned(APP_CACHE_LINE_BYTES)))
static uint16_t s_adc1_dma_buffer[
    APP_ADC_DMA_TOTAL_SAMPLES];

__attribute__(
    (at(APP_ADC2_DMA_BUFFER_ADDRESS),
     aligned(APP_CACHE_LINE_BYTES)))
static uint16_t s_adc2_dma_buffer[
    APP_ADC_DMA_TOTAL_SAMPLES];

#else

#error "This file currently expects Keil ARM Compiler 5."

#endif

#define ADC_PAIR_READY_ADC1      (0x01U)
#define ADC_PAIR_READY_ADC2      (0x02U)
#define ADC_PAIR_READY_BOTH      (0x03U)

static AdcPairQueue s_pair_queue;

static volatile uint8_t s_half_ready_mask = 0U;
static volatile uint8_t s_full_ready_mask = 0U;

static volatile uint8_t s_half_in_use[2] =
{
    0U,
    0U
};

static volatile uint32_t s_generation[2] =
{
    0U,
    0U
};

static volatile uint32_t s_sequence = 0U;

static volatile uint32_t s_dropped_blocks = 0U;
static volatile uint32_t s_pair_mismatch_count = 0U;
static volatile uint32_t s_dma_error_count = 0U;

static uint32_t s_sample_rate_hz =
    APP_ADC_SAMPLE_RATE_HZ;

/* =========================================================
 * Cache维护
 * ========================================================= */

static void BSP_ADCPair_CacheCleanInvalidate(
    void *address,
    uint32_t bytes)
{
    uintptr_t start;
    uintptr_t end;

    start =
        ((uintptr_t)address) &
        ~((uintptr_t)APP_CACHE_LINE_BYTES - 1U);

    end =
        ((uintptr_t)address +
         bytes +
         APP_CACHE_LINE_BYTES - 1U) &
        ~((uintptr_t)APP_CACHE_LINE_BYTES - 1U);

    SCB_CleanInvalidateDCache_by_Addr(
        (uint32_t *)start,
        (int32_t)(end - start));
}

static void BSP_ADCPair_CacheInvalidate(
    void *address,
    uint32_t bytes)
{
    uintptr_t start;
    uintptr_t end;

    start =
        ((uintptr_t)address) &
        ~((uintptr_t)APP_CACHE_LINE_BYTES - 1U);

    end =
        ((uintptr_t)address +
         bytes +
         APP_CACHE_LINE_BYTES - 1U) &
        ~((uintptr_t)APP_CACHE_LINE_BYTES - 1U);

    SCB_InvalidateDCache_by_Addr(
        (uint32_t *)start,
        (int32_t)(end - start));
}

/* =========================================================
 * 内部状态复位
 * ========================================================= */

static void BSP_ADCPair_ResetRuntimeState(void)
{
    AdcPairQueue_Init(&s_pair_queue);

    s_half_ready_mask = 0U;
    s_full_ready_mask = 0U;

    s_half_in_use[0] = 0U;
    s_half_in_use[1] = 0U;

    s_generation[0] = 0U;
    s_generation[1] = 0U;

    s_sequence = 0U;

    s_dropped_blocks = 0U;
    s_pair_mismatch_count = 0U;
    s_dma_error_count = 0U;
}

/* =========================================================
 * ADC校准
 * ========================================================= */

static bool BSP_ADCPair_CalibrateOne(
    ADC_HandleTypeDef *hadc)
{
    HAL_StatusTypeDef status;

#if defined(ADC_CALIB_OFFSET_LINEARITY)

    status = HAL_ADCEx_Calibration_Start(
        hadc,
        ADC_CALIB_OFFSET_LINEARITY,
        ADC_SINGLE_ENDED);

#else

    status = HAL_ADCEx_Calibration_Start(
        hadc,
        ADC_CALIB_OFFSET,
        ADC_SINGLE_ENDED);

#endif

    return (status == HAL_OK);
}

/* =========================================================
 * DMA完成配对
 * ========================================================= */

static void BSP_ADCPair_OnChannelReady(
    uint8_t buffer_half,
    uint8_t channel_ready_bit)
{
    volatile uint8_t *ready_mask;
    uint8_t current_mask;
    uint32_t offset;

    AdcPairBlock block;

    if (buffer_half > 1U)
    {
        return;
    }

    ready_mask =
        (buffer_half == 0U)
        ? &s_half_ready_mask
        : &s_full_ready_mask;

    current_mask = *ready_mask;

    /*
     * 同一个ADC在另一路ADC到达前，
     * 又产生了相同半区事件。
     *
     * 正常情况下不应发生。
     */
    if ((current_mask & channel_ready_bit) != 0U)
    {
        s_pair_mismatch_count++;

        /*
         * 丢弃上一组不完整配对状态，
         * 从当前事件重新开始等待。
         */
        current_mask = 0U;
    }

    current_mask |= channel_ready_bit;
    *ready_mask = current_mask;

    /*
     * 还没有等到两路对应半区都完成。
     */
    if (current_mask != ADC_PAIR_READY_BOTH)
    {
        return;
    }

    /*
     * 已经形成完整配对，
     * 清除该半区的就绪掩码。
     */
    *ready_mask = 0U;

    /*
     * 只要DMA再次完成这一半缓冲，
     * generation就增加。
     *
     * 即使CPU还没处理上一块，
     * 也能通过generation发现覆盖。
     */
    s_generation[buffer_half]++;

    /*
     * 上一次同一半缓冲仍在队列或主循环处理中。
     * 当前数据已经覆盖旧数据。
     */
    if (s_half_in_use[buffer_half] != 0U)
    {
        s_dropped_blocks++;
        return;
    }

    offset =
        (buffer_half == 0U)
        ? 0U
        : APP_ADC_BLOCK_SAMPLES;

    block.sequence       = s_sequence++;
    block.timestamp_us   = BSP_Time_GetUs();
    block.sample_rate_hz = s_sample_rate_hz;
    block.sample_count   = APP_ADC_BLOCK_SAMPLES;
    block.buffer_half    = buffer_half;
    block.generation     = s_generation[buffer_half];
    block.overwritten    = false;

    block.adc1_data =
        &s_adc1_dma_buffer[offset];

    block.adc2_data =
        &s_adc2_dma_buffer[offset];

    s_half_in_use[buffer_half] = 1U;

    if (!AdcPairQueue_PushFromISR(
            &s_pair_queue,
            &block))
    {
        s_half_in_use[buffer_half] = 0U;
        s_dropped_blocks++;
    }
}

/* =========================================================
 * 公共接口
 * ========================================================= */

bool BSP_ADCPair_Init(void)
{
    BSP_ADCPair_ResetRuntimeState();

    s_sample_rate_hz =
        APP_ADC_SAMPLE_RATE_HZ;

    return BSP_ADCPair_SetSampleRate(
        s_sample_rate_hz);
}

bool BSP_ADCPair_SetSampleRate(
    uint32_t sample_rate_hz)
{
    uint32_t prescaler;
    uint32_t timer_tick_hz;
    uint32_t period;

    if ((sample_rate_hz == 0U) ||
        (sample_rate_hz > BOARD_TIMER_BASE_HZ))
    {
        return false;
    }

    if ((BOARD_TIM2_CLOCK_HZ %
         BOARD_TIMER_BASE_HZ) != 0U)
    {
        return false;
    }

    prescaler =
        (BOARD_TIM2_CLOCK_HZ /
         BOARD_TIMER_BASE_HZ) - 1U;

    timer_tick_hz =
        BOARD_TIM2_CLOCK_HZ /
        (prescaler + 1U);

    /*
     * 第一版要求采样率必须整除1 MHz，
     * 防止设置值和真实采样率不一致。
     */
    if ((timer_tick_hz % sample_rate_hz) != 0U)
    {
        return false;
    }

    period =
        timer_tick_hz / sample_rate_hz;

    if (period == 0U)
    {
        return false;
    }

    (void)HAL_TIM_Base_Stop(&htim2);

    __HAL_TIM_SET_PRESCALER(
        &htim2,
        prescaler);

    __HAL_TIM_SET_AUTORELOAD(
        &htim2,
        period - 1U);

    __HAL_TIM_SET_COUNTER(
        &htim2,
        0U);

if (HAL_TIM_GenerateEvent(
        &htim2,
        TIM_EVENTSOURCE_UPDATE) != HAL_OK)
{
    return false;
}

/*
 * 软件产生更新事件后会置位UIF。
 * 当前没有开启TIM2中断，但仍清除标志，避免留下旧状态。
 */
__HAL_TIM_CLEAR_FLAG(
    &htim2,
    TIM_FLAG_UPDATE);


    s_sample_rate_hz = sample_rate_hz;

    return true;
}

uint32_t BSP_ADCPair_GetSampleRate(void)
{
    return s_sample_rate_hz;
}

bool BSP_ADCPair_Start(void)
{
    HAL_StatusTypeDef status;

    /*
     * 防止重复启动。
     */
    BSP_ADCPair_Stop();
    BSP_ADCPair_ResetRuntimeState();

    /*
     * ADC必须在未运行时完成校准。
     */
    if (!BSP_ADCPair_CalibrateOne(&hadc1))
    {
        return false;
    }

    if (!BSP_ADCPair_CalibrateOne(&hadc2))
    {
        return false;
    }

    /*
     * DMA开始接收之前维护Cache，
     * 避免脏Cache Line后续回写覆盖DMA数据。
     */
    BSP_ADCPair_CacheCleanInvalidate(
        s_adc1_dma_buffer,
        sizeof(s_adc1_dma_buffer));

    BSP_ADCPair_CacheCleanInvalidate(
        s_adc2_dma_buffer,
        sizeof(s_adc2_dma_buffer));

    /*
     * 两个ADC都由TIM2 TRGO触发。
     * 当前TIM2尚未启动，因此不会立即转换。
     */
    status = HAL_ADC_Start_DMA(
        &hadc1,
        (uint32_t *)s_adc1_dma_buffer,
        APP_ADC_DMA_TOTAL_SAMPLES);

    if (status != HAL_OK)
    {
        return false;
    }

    status = HAL_ADC_Start_DMA(
        &hadc2,
        (uint32_t *)s_adc2_dma_buffer,
        APP_ADC_DMA_TOTAL_SAMPLES);

    if (status != HAL_OK)
    {
        (void)HAL_ADC_Stop_DMA(&hadc1);
        return false;
    }

    /*
     * 最后启动TIM2，开始产生100 kHz触发。
     */
    status = HAL_TIM_Base_Start(&htim2);

    if (status != HAL_OK)
    {
        (void)HAL_ADC_Stop_DMA(&hadc1);
        (void)HAL_ADC_Stop_DMA(&hadc2);

        return false;
    }

    return true;
}

void BSP_ADCPair_Stop(void)
{
    /*
     * 先停止触发，再停止ADC和DMA。
     */
    (void)HAL_TIM_Base_Stop(&htim2);

    (void)HAL_ADC_Stop_DMA(&hadc1);
    (void)HAL_ADC_Stop_DMA(&hadc2);
}

bool BSP_ADCPair_PopBlock(
    AdcPairBlock *block)
{
    uint32_t offset;

    if (block == 0)
    {
        return false;
    }

    if (!AdcPairQueue_Pop(
            &s_pair_queue,
            block))
    {
        return false;
    }

    if (block->buffer_half > 1U)
    {
        block->overwritten = true;
        return true;
    }

    /*
     * 如果generation变化，说明DMA已经重新写过该半区。
     */
    if (block->generation !=
        s_generation[block->buffer_half])
    {
        block->overwritten = true;
        return true;
    }

    offset =
        (block->buffer_half == 0U)
        ? 0U
        : APP_ADC_BLOCK_SAMPLES;

    /*
     * CPU读取DMA刚写入的数据前，
     * 对两路对应半缓冲执行Invalidate。
     */
    BSP_ADCPair_CacheInvalidate(
        &s_adc1_dma_buffer[offset],
        APP_ADC_BLOCK_SAMPLES *
        sizeof(uint16_t));

    BSP_ADCPair_CacheInvalidate(
        &s_adc2_dma_buffer[offset],
        APP_ADC_BLOCK_SAMPLES *
        sizeof(uint16_t));

    __DMB();

    return true;
}

void BSP_ADCPair_ReleaseBlock(
    const AdcPairBlock *block)
{
    if ((block == 0) ||
        (block->buffer_half > 1U))
    {
        return;
    }

    s_half_in_use[block->buffer_half] = 0U;

    __DMB();
}

uint32_t BSP_ADCPair_GetDroppedBlocks(void)
{
    return s_dropped_blocks;
}

uint32_t BSP_ADCPair_GetPairMismatchCount(void)
{
    return s_pair_mismatch_count;
}

uint32_t BSP_ADCPair_GetDmaErrorCount(void)
{
    return s_dma_error_count;
}

uint32_t BSP_ADCPair_GetQueueCount(void)
{
    return AdcPairQueue_Count(
        &s_pair_queue);
}

/* =========================================================
 * HAL ADC DMA回调
 * ========================================================= */

void HAL_ADC_ConvHalfCpltCallback(
    ADC_HandleTypeDef *hadc)
{
    if (hadc == 0)
    {
        return;
    }

    if (hadc->Instance == ADC1)
    {
        BSP_ADCPair_OnChannelReady(
            0U,
            ADC_PAIR_READY_ADC1);
    }
    else if (hadc->Instance == ADC2)
    {
        BSP_ADCPair_OnChannelReady(
            0U,
            ADC_PAIR_READY_ADC2);
    }
}

void HAL_ADC_ConvCpltCallback(
    ADC_HandleTypeDef *hadc)
{
    if (hadc == 0)
    {
        return;
    }

    if (hadc->Instance == ADC1)
    {
        BSP_ADCPair_OnChannelReady(
            1U,
            ADC_PAIR_READY_ADC1);
    }
    else if (hadc->Instance == ADC2)
    {
        BSP_ADCPair_OnChannelReady(
            1U,
            ADC_PAIR_READY_ADC2);
    }
}

void HAL_ADC_ErrorCallback(
    ADC_HandleTypeDef *hadc)
{
    if (hadc == 0)
    {
        return;
    }

    if ((hadc->Instance == ADC1) ||
        (hadc->Instance == ADC2))
    {
        s_dma_error_count++;
    }
}
