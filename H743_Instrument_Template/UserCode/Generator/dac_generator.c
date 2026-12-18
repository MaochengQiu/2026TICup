#include "dac_generator.h"

#include "wave_table.h"

#include "app_config.h"
#include "board_config.h"

#include "dac.h"
#include "tim.h"
#include "main.h"

#include <stdint.h>

/*
 * DAC DMA波表固定放在D2 SRAM：
 *
 * 0x30002000
 *
 * 当前工程使用Keil ARM Compiler 5。
 */
#if defined(__CC_ARM)

__attribute__(
    (at(APP_DAC_DMA_BUFFER_ADDRESS),
     aligned(APP_CACHE_LINE_BYTES)))
static uint32_t
s_dac_wave_table[APP_DAC_TABLE_SAMPLES];

#else

#error "This file currently expects Keil ARM Compiler 5."

#endif

static bool s_initialized = false;
static bool s_running = false;

static float s_actual_frequency_hz = 0.0f;

static void DACGenerator_CleanCache(
    void *address,
    uint32_t bytes)
{
    uintptr_t start;
    uintptr_t end;

    start =
        (uintptr_t)address &
        ~(uintptr_t)(APP_CACHE_LINE_BYTES - 1UL);

    end =
        ((uintptr_t)address +
         (uintptr_t)bytes +
         (uintptr_t)APP_CACHE_LINE_BYTES -
         1UL) &
        ~(uintptr_t)(APP_CACHE_LINE_BYTES - 1UL);

    SCB_CleanDCache_by_Addr(
        (uint32_t *)start,
        (int32_t)(end - start));
}

static bool DACGenerator_ConfigureTimer(
    float frequency_hz)
{
    float update_rate_hz;
    float total_divider;
    float period_plus_one_float;

    uint32_t prescaler_plus_one;
    uint32_t period_plus_one;

    if ((frequency_hz <
         APP_DAC_MIN_FREQUENCY_HZ) ||
        (frequency_hz >
         APP_DAC_MAX_FREQUENCY_HZ))
    {
        return false;
    }

    update_rate_hz =
        frequency_hz *
        (float)APP_DAC_TABLE_SAMPLES;

    if ((update_rate_hz <= 0.0f) ||
        (update_rate_hz >
         (float)BOARD_TIM6_CLOCK_HZ))
    {
        return false;
    }

    /*
     * TIM6更新率：
     *
     * TIM6CLK /
     * ((PSC + 1) * (ARR + 1))
     */
    total_divider =
        (float)BOARD_TIM6_CLOCK_HZ /
        update_rate_hz;

    /*
     * 选择尽可能小的PSC，
     * 同时保证ARR不超过16位。
     */
    prescaler_plus_one =
        (uint32_t)(
            total_divider /
            65536.0f);

    if (((float)prescaler_plus_one *
         65536.0f) <
        total_divider)
    {
        prescaler_plus_one++;
    }

    if (prescaler_plus_one < 1UL)
    {
        prescaler_plus_one = 1UL;
    }

    if (prescaler_plus_one > 65536UL)
    {
        return false;
    }

    period_plus_one_float =
        (float)BOARD_TIM6_CLOCK_HZ /
        (update_rate_hz *
         (float)prescaler_plus_one);

    period_plus_one =
        (uint32_t)(
            period_plus_one_float +
            0.5f);

    /*
     * 处理浮点取整后偶然超过65536的情况。
     */
    if ((period_plus_one > 65536UL) &&
        (prescaler_plus_one < 65536UL))
    {
        prescaler_plus_one++;

        period_plus_one_float =
            (float)BOARD_TIM6_CLOCK_HZ /
            (update_rate_hz *
             (float)prescaler_plus_one);

        period_plus_one =
            (uint32_t)(
                period_plus_one_float +
                0.5f);
    }

    if ((period_plus_one < 1UL) ||
        (period_plus_one > 65536UL))
    {
        return false;
    }

    /*
     * 停止TIM6后再修改PSC和ARR。
     */
    (void)HAL_TIM_Base_Stop(
        &htim6);

    htim6.Init.Prescaler =
        prescaler_plus_one - 1UL;

    htim6.Init.Period =
        period_plus_one - 1UL;

    htim6.Instance->PSC =
        prescaler_plus_one - 1UL;

    htim6.Instance->ARR =
        period_plus_one - 1UL;

    htim6.Instance->CNT = 0UL;

    /*
     * 立即装载新的PSC和ARR。
     */
    htim6.Instance->EGR =
        TIM_EGR_UG;

    __HAL_TIM_CLEAR_FLAG(
        &htim6,
        TIM_FLAG_UPDATE);

    s_actual_frequency_hz =
        (float)BOARD_TIM6_CLOCK_HZ /
        ((float)prescaler_plus_one *
         (float)period_plus_one *
         (float)APP_DAC_TABLE_SAMPLES);

    return true;
}

bool DACGenerator_Init(void)
{
    s_initialized = false;
    s_running = false;

    s_actual_frequency_hz = 0.0f;

    if ((APP_DAC_TABLE_SAMPLES < 4U) ||
        (BOARD_TIM6_CLOCK_HZ == 0UL) ||
        (BOARD_DAC_REFERENCE_VOLTAGE_V <=
         0.0f))
    {
        return false;
    }

    /*
     * 0x30002000至下一个预留4KB区域之间
     * 足以保存当前波表。
     */
    if (sizeof(s_dac_wave_table) >
        0x1000UL)
    {
        return false;
    }

    s_initialized = true;

    return true;
}

static bool DACGenerator_StartPreparedTable(
    float frequency_hz)
{
    HAL_StatusTypeDef status;

    if (!DACGenerator_ConfigureTimer(
            frequency_hz))
    {
        s_actual_frequency_hz = 0.0f;
        return false;
    }

    /*
     * CPU写完波表后，
     * DMA读取前必须Clean D-Cache。
     */
    DACGenerator_CleanCache(
        s_dac_wave_table,
        sizeof(s_dac_wave_table));

    /*
     * 先启动DAC DMA，
     * 再启动TIM6触发。
     */
    status =
        HAL_DAC_Start_DMA(
            &hdac1,
            DAC_CHANNEL_1,
            s_dac_wave_table,
            APP_DAC_TABLE_SAMPLES,
            DAC_ALIGN_12B_R);

    if (status != HAL_OK)
    {
        s_actual_frequency_hz = 0.0f;
        return false;
    }

    /*
     * 静态循环波表不需要HT和TC回调。
     * DMA错误中断继续保留。
     */
    if (hdac1.DMA_Handle1 != 0)
    {
        __HAL_DMA_DISABLE_IT(
            hdac1.DMA_Handle1,
            DMA_IT_HT);

        __HAL_DMA_DISABLE_IT(
            hdac1.DMA_Handle1,
            DMA_IT_TC);
    }

    status =
        HAL_TIM_Base_Start(
            &htim6);

    if (status != HAL_OK)
    {
        (void)HAL_DAC_Stop_DMA(
            &hdac1,
            DAC_CHANNEL_1);

        s_actual_frequency_hz = 0.0f;
        return false;
    }

    s_running = true;

    return true;
}

bool DACGenerator_StartSine(
    float frequency_hz,
    float amplitude_vpp,
    float offset_v)
{
    if (!s_initialized)
    {
        return false;
    }

    if (s_running)
    {
        DACGenerator_Stop();
    }

    if (!WaveTable_GenerateSine12(
            s_dac_wave_table,
            APP_DAC_TABLE_SAMPLES,
            BOARD_DAC_REFERENCE_VOLTAGE_V,
            amplitude_vpp,
            offset_v))
    {
        return false;
    }

    return DACGenerator_StartPreparedTable(
        frequency_hz);
}

bool DACGenerator_StartTriangle(
    float frequency_hz,
    float amplitude_vpp,
    float offset_v)
{
    if (!s_initialized)
    {
        return false;
    }

    if (s_running)
    {
        DACGenerator_Stop();
    }

    if (!WaveTable_GenerateTriangle12(
            s_dac_wave_table,
            APP_DAC_TABLE_SAMPLES,
            BOARD_DAC_REFERENCE_VOLTAGE_V,
            amplitude_vpp,
            offset_v))
    {
        return false;
    }

    return DACGenerator_StartPreparedTable(
        frequency_hz);
}

bool DACGenerator_StartSquare(
    float frequency_hz,
    float amplitude_vpp,
    float offset_v,
    float duty_cycle_percent)
{
    if (!s_initialized)
    {
        return false;
    }

    if (s_running)
    {
        DACGenerator_Stop();
    }

    if (!WaveTable_GenerateSquare12(
            s_dac_wave_table,
            APP_DAC_TABLE_SAMPLES,
            BOARD_DAC_REFERENCE_VOLTAGE_V,
            amplitude_vpp,
            offset_v,
            duty_cycle_percent))
    {
        return false;
    }

    return DACGenerator_StartPreparedTable(
        frequency_hz);
}


void DACGenerator_Stop(void)
{
    if (!s_initialized)
    {
        return;
    }

    (void)HAL_TIM_Base_Stop(
        &htim6);

    (void)HAL_DAC_Stop_DMA(
        &hdac1,
        DAC_CHANNEL_1);

    s_running = false;
    s_actual_frequency_hz = 0.0f;
}

bool DACGenerator_IsRunning(void)
{
    return s_running;
}

float DACGenerator_GetActualFrequencyHz(void)
{
    return s_actual_frequency_hz;
}
