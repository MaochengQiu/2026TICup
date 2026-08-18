#include "adc_proc.h"
#include "adc.h"   /* hadc1 句柄 */
#include "tim.h"   /* htim2 句柄 */

/* =========================================================
 * ADC 环形缓存
 *
 * 作用：
 * ADC 采到的数据会不断写进 adc_ring。
 * 后面 DAC 输出时，会从 adc_ring 里面读取“过去的波形点”，
 * 从而实现相位延迟。
 *
 * 注意：
 * 这里不能加 static。
 * 因为 phase_calc.c 里面也要读取 adc_ring。
 * ========================================================= */
__attribute__((section(".DMA_Buffer"), aligned(32)))
uint16_t adc_ring[RING_SIZE];

/* =========================================================
 * ADC DMA 小缓冲区
 *
 * ADC 不是直接写 65536 大环形缓存。
 * 它先写这个 256 点的小缓冲区。
 * 每满半个缓冲区，也就是 128 点，就搬运到 adc_ring。
 *
 * 这个变量只在 adc_proc.c 自己内部用，
 * 所以可以 static。
 * ========================================================= */
__attribute__((section(".DMA_Buffer"), aligned(32)))
static uint16_t adc_dma_buf[ADC_DMA_SIZE];

/* ADC 环形缓存当前写入位置 */
volatile uint32_t adc_write_pos = 0;

/* =========================================================
 * 函数：adc_proc_init
 *
 * 功能：
 * 1. 先把整个环形缓存填成中点 2048
 * 2. 启动 ADC DMA
 * 3. 启动 TIM2，让 TIM2 以 1MHz 触发 ADC 采样
 * ========================================================= */
void adc_proc_init(void)
{
    uint32_t i;

    /* 先把环形缓存全部填成中点，避免刚启动时读到乱值 */
    for (i = 0; i < RING_SIZE; i++)
    {
        adc_ring[i] = 2048u;
    }

    adc_write_pos = 0;

    /* 启动 ADC DMA
     * 注意：CubeMX 里 ADC1 必须已经配置为 DMA Circular Mode
     */
    HAL_ADC_Start_DMA(&hadc1, (uint32_t *)adc_dma_buf, ADC_DMA_SIZE);

    /* 启动 TIM2
     * TIM2 的 TRGO 会触发 ADC 采样
     */
    HAL_TIM_Base_Start(&htim2);
}

/* =========================================================
 * ADC DMA 半传输完成回调
 *
 * 当 adc_dma_buf[0] ~ adc_dma_buf[127] 填满时，
 * HAL 库会自动调用这个函数。
 * 我们把前半部分搬到 adc_ring。
 * ========================================================= */
void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *hadc)
{
    uint32_t i;

    if (hadc->Instance == ADC1)
    {
        for (i = 0; i < ADC_DMA_HALF; i++)
        {
adc_ring[adc_write_pos] = adc_dma_buf[i];
adc_write_pos = (adc_write_pos + 1u) & RING_MASK;

        }
    }
}

/* =========================================================
 * ADC DMA 全传输完成回调
 *
 * 当 adc_dma_buf[128] ~ adc_dma_buf[255] 填满时，
 * HAL 库会自动调用这个函数。
 * 我们把后半部分搬到 adc_ring。
 * ========================================================= */
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
    uint32_t i;

    if (hadc->Instance == ADC1)
    {
        for (i = ADC_DMA_HALF; i < ADC_DMA_SIZE; i++)
        {
adc_ring[adc_write_pos] = adc_dma_buf[i];
adc_write_pos = (adc_write_pos + 1u) & RING_MASK;

        }
    }
}

