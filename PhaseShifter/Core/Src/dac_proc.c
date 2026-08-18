#include "dac_proc.h"
#include "adc_proc.h"    /* adc_write_pos */
#include "freq_meas.h"   /* input_freq_hz */
#include "phase_calc.h"  /* calc_delay_samples 等 */
#include "dac.h"         /* hdac1 */
#include "tim.h"         /* htim6 */

/* =========================================================
 * DAC DMA 双缓冲
 *
 * DAC_BUF_SIZE = 512
 * 前半区：dac_buf[0]   ~ dac_buf[255]
 * 后半区：dac_buf[256] ~ dac_buf[511]
 *
 * DMA 正在输出前半区时，CPU 填后半区；
 * DMA 正在输出后半区时，CPU 填前半区。
 * ========================================================= */
__attribute__((section(".DMA_Buffer"), aligned(32)))
uint16_t dac_buf[DAC_BUF_SIZE];

/* =========================================================
 * 用 DWT 做 us 级延时
 * 目的：让 DAC 启动点固定在 ADC DMA 半缓冲搬运后的中间位置
 * 避免每次 Reset 后 ADC/DAC 相对时序不同，导致 5kHz 相位乱跳
 * ========================================================= */
static void dwt_delay_us(uint32_t us)
{
    uint32_t start;
    uint32_t cycles;

    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;

    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

    start = DWT->CYCCNT;

    cycles = (SystemCoreClock / 1000000u) * us;

    while ((uint32_t)(DWT->CYCCNT - start) < cycles)
    {
    }
}

/* =========================================================
 * DAC 启动前同步到 ADC DMA 128 点搬运边界
 * ========================================================= */
static void dac_sync_to_adc_block(void)
{
    uint32_t old_wp;
    uint32_t timeout;

    old_wp = adc_write_pos;
    timeout = 1000000u;

    /* 等待 ADC DMA 回调搬运一次 128 点，使 adc_write_pos 发生变化 */
    while ((adc_write_pos == old_wp) && (timeout > 0u))
    {
        timeout--;
    }

    /*
     * ADC DMA 每 128us 搬运一次。
     * 这里等 64us，故意把 DAC 启动点放在两个 ADC 搬运点中间，
     * 避免刚好和 ADC 回调撞在一起。
     */
    dwt_delay_us(64u);
}


/* =========================================================
 * 函数：dac_proc_init
 *
 * 功能：
 * 1. 先把 DAC 缓冲区填成中点 2048
 * 2. 启动 DAC DMA
 * 3. 启动 TIM6，让 TIM6 以 1MHz 触发 DAC 输出
 * ========================================================= */
void dac_proc_init(void)
{
    uint32_t i;

    /* 先全部填成中点，防止刚启动时输出乱跳 */
    for (i = 0; i < DAC_BUF_SIZE; i++)
    {
        dac_buf[i] = 2048u;
    }

		    /*
     * 关键修改：
     * DAC 启动前先和 ADC DMA 搬运节奏同步。
     * 这个是为了解决 5kHz 每次 Reset 后相位随机跳的问题。
     */
    dac_sync_to_adc_block();
		
    /* 启动 DAC DMA
     * CubeMX 里 DAC1_OUT1 必须配置为 TIM6 TRGO 触发
     */
    HAL_DAC_Start_DMA(&hdac1,
                      DAC_CHANNEL_1,
                      (uint32_t *)dac_buf,
                      DAC_BUF_SIZE,
                      DAC_ALIGN_12B_R);

    /* 启动 TIM6，开始以 1MHz 节奏触发 DAC */
    HAL_TIM_Base_Start(&htim6);
}

/* =========================================================
 * 函数：fill_dac_half
 *
 * start_index = 0：
 *     填 dac_buf[0] ~ dac_buf[255]
 *
 * start_index = DAC_HALF：
 *     填 dac_buf[256] ~ dac_buf[511]
 *
 * 这就是整个移相器真正输出波形的地方。
 * ========================================================= */
//void fill_dac_half(uint32_t start_index)
//{
//    uint32_t i;
//    uint32_t wp;
//    float delay;
//    float read_pos;
//    float future;
//    uint16_t adc_val;
//    uint16_t dac_val;

//    /* 根据当前频率和设定相位，计算延迟多少个采样点 */
//delay = calc_delay_samples(1000.0f, phase_set_deg);

//    /* adc_write_pos 会被 ADC 中断不断改变
//     * 所以这里先拍一张“快照”
//     */
//    wp = adc_write_pos;

//    for (i = 0; i < DAC_HALF; i++)
//    {
//        /* =================================================
//         * 关键点：为什么要加 future？
//         *
//         * 当前 CPU 填进去的数据，不是马上输出。
//         * DMA 要过一小段时间才会输出到这个位置。
//         *
//         * 所以要提前按照“未来输出时刻”去读 ADC 历史数据。
//         *
//         * DAC_HALF = 256
//         * i 从 0 到 255
//         *
//         * future = 256 + i
//         * 表示这个点大约会在未来 256~511 us 后输出。
//         * ================================================= */
//        future = (float)(DAC_HALF + i);

//        /* 核心公式：
//         * 未来输出时刻 - 相位延迟 = 应该读取的历史输入位置
//         */
//        read_pos = (float)wp + future - delay;

//        /* 从 ADC 环形缓存中读取小数位置，自动线性插值 */
//        adc_val = ring_read_interp(read_pos);

//        /* ADC 数值转换成 DAC 数值，可带幅度和中点修正 */
//        dac_val = convert_adc_to_dac(adc_val);

//        dac_buf[start_index + i] = dac_val;
//    }
//}


//void fill_dac_half(uint32_t start_index)
//{
//    uint32_t i;
//    static uint32_t test_n = 0;
//    uint32_t pos;
//    uint16_t val;

//    for (i = 0; i < DAC_HALF; i++)
//    {
//        /*
//         * 产生一个 1kHz 左右的三角波
//         * DAC 采样率 1MHz
//         * 1000 个点一个周期
//         * 所以频率约等于 1000Hz
//         */
//        pos = test_n % 1000u;

//        if (pos < 250u)
//        {
//            val = 2048u + pos * 4u;
//        }
//        else if (pos < 750u)
//        {
//            val = 3048u - (pos - 250u) * 4u;
//        }
//        else
//        {
//            val = 1048u + (pos - 750u) * 4u;
//        }

//        dac_buf[start_index + i] = val;

//        test_n++;
//    }
//}



void fill_dac_half(uint32_t start_index)
{
    uint32_t i;
    uint32_t wp;
    float delay;
    float read_pos;
    float future;
    uint16_t adc_val;
    uint16_t dac_val;

    /* 先继续锁死 1000Hz，等 1kHz 的 0/180/270 都稳了，再恢复 input_freq_hz */

	if (freq_valid != 0)
{
    delay = calc_delay_samples(input_freq_hz, phase_set_deg);
}
else
{
    delay = calc_delay_samples(5000.0f, phase_set_deg);
}

    wp = adc_write_pos;

    for (i = 0; i < DAC_HALF; i++)
    {
        future = (float)(DAC_HALF + i);

        read_pos = (float)wp + future - delay;

        adc_val = ring_read_interp(read_pos);
        dac_val = convert_adc_to_dac(adc_val);

        dac_buf[start_index + i] = dac_val;
    }
}


/* =========================================================
 * DAC DMA 半传输完成回调
 *
 * DMA 已经输出完前半区，
 * 接下来 DMA 会去输出后半区，
 * 所以 CPU 现在要赶紧重新填前半区。
 * ========================================================= */
void HAL_DAC_ConvHalfCpltCallbackCh1(DAC_HandleTypeDef *hdac)
{
    if (hdac->Instance == DAC1)
    {
        fill_dac_half(0);
    }
}

/* =========================================================
 * DAC DMA 全传输完成回调
 *
 * DMA 已经输出完后半区，
 * 接下来 DMA 会回头输出前半区，
 * 所以 CPU 现在要赶紧重新填后半区。
 * ========================================================= */
void HAL_DAC_ConvCpltCallbackCh1(DAC_HandleTypeDef *hdac)
{
    if (hdac->Instance == DAC1)
    {
        fill_dac_half(DAC_HALF);
    }
}


