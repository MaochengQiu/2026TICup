#include "freq_meas.h"
#include "adc_proc.h"
#include "phase_calc.h"

/* 采样率 1MHz */
#define FREQ_FS_HZ        1000000.0f

/* 从过去的一段 ADC 波形里测频
 * 50000点 = 50ms
 * 100Hz 有约5个周期，10kHz 有约500个周期
 */
#define SCAN_SAMPLES      50000u

/* 避开最新写入区域，防止扫描时刚好被 ADC DMA 覆盖 */
#define SAFE_BACK_SAMPLES 3000u

/* 最多记录多少个周期 */
#define MAX_PERIODS       512u

/* 合法周期范围
 * 100Hz  -> 10000点
 * 10kHz  -> 100点
 */
#define PERIOD_MIN        80u
#define PERIOD_MAX        12000u

volatile float input_freq_hz = 1000.0f;
volatile uint8_t freq_valid = 0;
volatile uint8_t freq_locked = 0;

static uint32_t period_list[MAX_PERIODS];

/* 简单排序 */
static void sort_periods(uint32_t *buf, uint32_t n)
{
    uint32_t i;
    uint32_t j;
    uint32_t t;

    for (i = 0; i < n; i++)
    {
        for (j = i + 1u; j < n; j++)
        {
            if (buf[j] < buf[i])
            {
                t = buf[i];
                buf[i] = buf[j];
                buf[j] = t;
            }
        }
    }
}

/* 初始化频率变量，不再启动 TIM4 输入捕获 */
void freq_meas_init(void)
{
    input_freq_hz = 1000.0f;
    freq_valid = 0;
    freq_locked = 0;
}

/* 从 ADC 环形缓存里测频并锁定 */
void freq_meas_lock_from_adc_ring(void)
{
    uint32_t wp;
    uint32_t start;
    uint32_t i;
    uint32_t idx;

    uint16_t x;
    uint16_t xmin;
    uint16_t xmax;

    uint32_t mid;
    uint32_t low_th;
    uint32_t hys;

    uint8_t armed;

    uint32_t last_cross;
    uint32_t have_cross;
    uint32_t period;
    uint32_t period_count;

    uint32_t trim;
    uint32_t sum;
    uint32_t cnt;

    float avg_period;

    /* 取当前 ADC 写指针快照 */
    wp = adc_write_pos;

    /* 选择一段安全的历史波形：
     * 从 wp 往前 SAFE_BACK + SCAN_SAMPLES 个点开始扫
     */
    start = (wp - SAFE_BACK_SAMPLES - SCAN_SAMPLES) & RING_MASK;

    /* 先找最大最小值，用于估算中点和迟滞 */
    xmin = 4095u;
    xmax = 0u;

    for (i = 0; i < SCAN_SAMPLES; i++)
    {
        idx = (start + i) & RING_MASK;
        x = adc_ring[idx];

        if (x < xmin)
        {
            xmin = x;
        }

        if (x > xmax)
        {
            xmax = x;
        }
    }

    /* 如果幅度太小，说明没有有效输入，先保持默认 1kHz */
    if ((uint32_t)(xmax - xmin) < 200u)
    {
        input_freq_hz = 1000.0f;
        freq_valid = 0;
        freq_locked = 0;
        return;
    }

    mid = ((uint32_t)xmax + (uint32_t)xmin) / 2u;

    /* 迟滞，防止噪声在中点附近来回触发 */
    hys = ((uint32_t)xmax - (uint32_t)xmin) / 8u;

    if (hys < 20u)
    {
        hys = 20u;
    }

    if (mid > hys)
    {
        low_th = mid - hys;
    }
    else
    {
        low_th = 0u;
    }

    armed = 0u;
    have_cross = 0u;
    last_cross = 0u;
    period_count = 0u;

    /* 扫描上升过零点 */
    for (i = 0; i < SCAN_SAMPLES; i++)
    {
        idx = (start + i) & RING_MASK;
        x = adc_ring[idx];

        /* 先等波形低于 low_th，说明已经进入低半周 */
        if (armed == 0u)
        {
            if ((uint32_t)x < low_th)
            {
                armed = 1u;
            }
        }
        else
        {
            /* 从低半周重新穿过中点，认为是一次上升过零 */
            if ((uint32_t)x >= mid)
            {
                if (have_cross == 0u)
                {
                    last_cross = i;
                    have_cross = 1u;
                }
                else
                {
                    period = i - last_cross;
                    last_cross = i;

                    if ((period >= PERIOD_MIN) && (period <= PERIOD_MAX))
                    {
                        if (period_count < MAX_PERIODS)
                        {
                            period_list[period_count] = period;
                            period_count++;
                        }
                    }
                }

                armed = 0u;
            }
        }
    }

    if (period_count < 2u)
    {
        input_freq_hz = 1000.0f;
        freq_valid = 0;
        freq_locked = 0;
        return;
    }

    /* 排序，去掉极端周期 */
    sort_periods(period_list, period_count);

    if (period_count >= 8u)
    {
        trim = period_count / 4u;
    }
    else
    {
        trim = 0u;
    }

    sum = 0u;
    cnt = 0u;

    for (i = trim; i < (period_count - trim); i++)
    {
        sum += period_list[i];
        cnt++;
    }

    if (cnt == 0u)
    {
        input_freq_hz = 1000.0f;
        freq_valid = 0;
        freq_locked = 0;
        return;
    }

    avg_period = (float)sum / (float)cnt;

    input_freq_hz = FREQ_FS_HZ / avg_period;
    freq_valid = 1u;
    freq_locked = 1u;
}

