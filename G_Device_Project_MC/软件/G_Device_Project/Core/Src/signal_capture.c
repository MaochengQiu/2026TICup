#include "signal_capture.h"
#include "adc.h"
#include "tim.h"
#include <string.h>

#if defined(__CC_ARM) || defined(__ARMCC_VERSION) || defined(__GNUC__)
__attribute__((section(".ram_d2"), aligned(32)))
#endif
static uint16_t g_adc_dma_buf[APP_DMA_TOTAL_LEN];

static volatile uint8_t s_frame_ready = 0U;
static volatile uint8_t s_running = 0U;
static volatile uint32_t s_overrun_count = 0U;
static volatile uint32_t s_error_count = 0U;
static volatile uint32_t s_last_copy_us = 0U;

static void DwtInit(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0U;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

static uint32_t CyclesToUs(uint32_t cycles)
{
    return (uint32_t)((uint64_t)cycles * 1000000ULL / (uint64_t)SystemCoreClock);
}

static void CachePrepareForDma(void)
{
#if (__DCACHE_PRESENT == 1U)
    SCB_CleanInvalidateDCache_by_Addr((uint32_t *)g_adc_dma_buf,
                                     (int32_t)sizeof(g_adc_dma_buf));
#endif
}

static void CacheInvalidateAfterDma(void)
{
#if (__DCACHE_PRESENT == 1U)
    SCB_InvalidateDCache_by_Addr((uint32_t *)g_adc_dma_buf,
                                (int32_t)sizeof(g_adc_dma_buf));
#endif
}

uint8_t SignalCapture_Init(void)
{
    DwtInit();
    s_frame_ready = 0U;
    s_running = 0U;
    s_overrun_count = 0U;
    s_error_count = 0U;
    s_last_copy_us = 0U;
    memset(g_adc_dma_buf, 0, sizeof(g_adc_dma_buf));
    CachePrepareForDma();

    /* Offset calibration materially improves the small-signal error budget. */
    if (HAL_ADCEx_Calibration_Start(&hadc1, ADC_CALIB_OFFSET,
                                    ADC_SINGLE_ENDED) != HAL_OK)
    {
        ++s_error_count;
        return 1U;
    }
    return 0U;
}

uint8_t SignalCapture_Start(void)
{
    if (s_running)
    {
        SignalCapture_Stop();
    }

    s_frame_ready = 0U;
    CachePrepareForDma();
    __HAL_TIM_SET_COUNTER(&htim3, 0U);
    __HAL_ADC_CLEAR_FLAG(&hadc1, ADC_FLAG_OVR | ADC_FLAG_EOC | ADC_FLAG_EOS);

    if (HAL_ADC_Start_DMA(&hadc1, (uint32_t *)g_adc_dma_buf,
                          APP_DMA_TOTAL_LEN) != HAL_OK)
    {
        ++s_error_count;
        return 1U;
    }
    if (HAL_TIM_Base_Start(&htim3) != HAL_OK)
    {
        (void)HAL_ADC_Stop_DMA(&hadc1);
        ++s_error_count;
        return 1U;
    }
    s_running = 1U;
    return 0U;
}

void SignalCapture_Stop(void)
{
    (void)HAL_TIM_Base_Stop(&htim3);
    (void)HAL_ADC_Stop_DMA(&hadc1);
    s_running = 0U;
}

void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *hadc)
{
    (void)hadc; /* One-shot frame mode does not consume half-transfer events. */
}

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance != ADC1) return;

    /* Freeze the frame before any CPU copy/analysis. */
    (void)HAL_TIM_Base_Stop(&htim3);
    s_running = 0U;
    if (s_frame_ready)
    {
        ++s_overrun_count;
    }
    s_frame_ready = 1U;
}

void HAL_ADC_ErrorCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance == ADC1)
    {
        (void)HAL_TIM_Base_Stop(&htim3);
        s_running = 0U;
        ++s_error_count;
    }
}

uint8_t SignalCapture_FetchFrame(uint16_t *out_buf, uint32_t n)
{
    uint32_t t0;
    uint32_t t1;

    if ((out_buf == NULL) || (n < APP_N_FFT) || (!s_frame_ready))
    {
        return 0U;
    }

    CacheInvalidateAfterDma();
    t0 = DWT->CYCCNT;
    memcpy(out_buf, g_adc_dma_buf, sizeof(g_adc_dma_buf));
    t1 = DWT->CYCCNT;
    s_last_copy_us = CyclesToUs(t1 - t0);
    s_frame_ready = 0U;

    /* Explicitly close the one-shot DMA transaction before the next Start. */
    (void)HAL_ADC_Stop_DMA(&hadc1);
    return 1U;
}

uint32_t SignalCapture_GetDroppedFrames(void)
{
    return s_overrun_count;
}

uint32_t SignalCapture_GetLastCopyUs(void)
{
    return s_last_copy_us;
}

uint32_t SignalCapture_GetErrorCount(void)
{
    return s_error_count;
}

uint8_t SignalCapture_IsRunning(void)
{
    return s_running;
}
