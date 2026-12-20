#include "phase_calc.h"
#include "adc_proc.h"   /* 使用 adc_ring */
#include "freq_meas.h"  /* 后面会使用 input_freq_hz */

/* =========================================================
 * 全局变量定义
 * ========================================================= */

/* 默认相位先设成 180 度
 * 因为题目基本要求第一个就是 180 度
 */
//float phase_set_deg = 315.0f;

volatile float phase_set_deg = 0.0f;


/* 输出增益，先设为 1.0
 * 后面看示波器幅度再调整
 */
float out_gain = 1.0f;

/* ADC 和 DAC 的数字中点 */
float adc_mid = 2048.0f;
float dac_mid = 2048.0f;

/* 全局固定时间补偿，单位 us
 * 现在先设为 0，后面到示波器校准步骤再改
 */
float global_time_cal_us = 86.0f;

/* 校准频点
 * 覆盖题目要求的 100 Hz ~ 10 kHz
 */
float cal_freq[CAL_POINTS] =
{
    100.0f,
    500.0f,
    1000.0f,
    2000.0f,
    5000.0f,
    10000.0f
};

/* 各频点相位补偿表
 * 现在全是 0
 * 后面用示波器测出来误差后，再把补偿值填进来
 */
float cal_phase[CAL_POINTS] =
{
    1.4f,     /* 100 Hz */
    1.4f,     /* 500 Hz */
    1.4f,     /* 1 kHz */
    1.4f,     /* 2 kHz */
    1.4f,     /* 5 kHz */
    1.4f      /* 10 kHz */
};
/* =========================================================
 * 函数：按频率查相位补偿
 * 功能：如果输入频率刚好在表中两个频点之间，就线性插值
 * ========================================================= */
float get_phase_cal(float f)
{
    if (f <= cal_freq[0])
    {
        return cal_phase[0];
    }

    if (f >= cal_freq[CAL_POINTS - 1])
    {
        return cal_phase[CAL_POINTS - 1];
    }

    for (int i = 0; i < (int)(CAL_POINTS - 1); i++)
    {
        if ((f >= cal_freq[i]) && (f <= cal_freq[i + 1]))
        {
            float k;

            k = (f - cal_freq[i]) / (cal_freq[i + 1] - cal_freq[i]);

            return cal_phase[i] * (1.0f - k) + cal_phase[i + 1] * k;
        }
    }

    return 0.0f;
}

/* =========================================================
 * 函数：计算延迟采样点数
 *
 * 举例：
 * 采样率 1MHz，输入 1kHz
 * 一个周期 = 1000 个采样点
 *
 * 如果设定 180 度：
 * 延迟 = 3.5 个周期 = 3500 个点
 *
 * 如果设定 270 度：
 * 延迟 = 3.75 个周期 = 3750 个点
 *
 * 注意：
 * 多出来的 3 个完整周期不会影响示波器看到的相位，
 * 因为示波器只关心一个周期内的相位差。
 * ========================================================= */
float calc_delay_samples(float f, float phase_deg)
{
    float phase_cal;
    float phase_used;
    float spp;
    float delay;

    /* 防止频率异常导致除零 */
    if (f < 50.0f)
    {
        f = 50.0f;
    }

    if (f > 20000.0f)
    {
        f = 20000.0f;
    }

    /* 查表获得当前频率下的相位补偿 */
    phase_cal = get_phase_cal(f);

    /* 实际使用的相位 = 用户设定相位 + 校准补偿 */
    phase_used = phase_deg + phase_cal;

    /* 把相位限制在 0~360 度之间 */
    while (phase_used >= 360.0f)
    {
        phase_used -= 360.0f;
    }

    while (phase_used < 0.0f)
    {
        phase_used += 360.0f;
    }

    /* 每周期采样点数 */
    spp = FS_HZ / f;

    /* 核心公式：延迟点数 */
    delay = spp * (DELAY_N + phase_used / 360.0f);

    /* 固定时间补偿
     * 1 us 对应 1 个采样点，因为采样率是 1 MHz
     */
    delay -= global_time_cal_us * 1e-6f * FS_HZ;

    return delay;
}

/* =========================================================
 * 函数：环形缓存线性插值读取
 *
 * 为什么要插值？
 * 10 kHz 输入时：
 * 一个周期 100 个点
 * 一个采样点对应 3.6 度
 *
 * 题目满分相位误差要求 <= 2 度
 * 所以不能只读整数点，必须读“小数点位置”
 * ========================================================= */
//uint16_t ring_read_interp(float read_pos)
//{
//    uint32_t idx0;
//    uint32_t idx1;
//    float frac;
//    float x0;
//    float x1;
//    float y;

//    /* 处理 read_pos 小于 0 的情况 */
//    while (read_pos < 0.0f)
//    {
//        read_pos += (float)RING_SIZE;
//    }

//    /* 处理 read_pos 超过环形缓存长度的情况 */
//    while (read_pos >= (float)RING_SIZE)
//    {
//        read_pos -= (float)RING_SIZE;
//    }

//    /* idx0 是整数位置 */
//    idx0 = (uint32_t)read_pos;

//    /* frac 是小数部分 */
//    frac = read_pos - (float)idx0;

///* idx1 是 idx0 后一个点 */
//idx1 = (idx0 + 1u) & RING_MASK;

///* 取出两个相邻采样点 */
//x0 = (float)adc_ring[idx0 & RING_MASK];
//x1 = (float)adc_ring[idx1];

///* 线性插值 */
//y = x0 * (1.0f - frac) + x1 * frac;
//    /* 限幅，防止超过 DAC/ADC 12位范围 */
//    if (y < 0.0f)
//    {
//        y = 0.0f;
//    }

//    if (y > 4095.0f)
//    {
//        y = 4095.0f;
//    }

//    return (uint16_t)(y + 0.5f);
//}


uint16_t ring_read_interp(float read_pos)
{
    uint32_t idx0;
    uint32_t idx1;
    float frac;
    float x0;
    float x1;
    float y;

    /* 处理 read_pos 小于 0 的情况 */
    while (read_pos < 0.0f)
    {
        read_pos += (float)RING_SIZE;
    }

    /* 处理 read_pos 超过环形缓存长度的情况 */
    while (read_pos >= (float)RING_SIZE)
    {
        read_pos -= (float)RING_SIZE;
    }

    /* idx0 是左边那个点 */
    idx0 = (uint32_t)read_pos;

    /* frac 是小数部分 */
    frac = read_pos - (float)idx0;

    /* idx1 应该是 idx0 后一个点，不是前一个点 */
    idx1 = (idx0 + 1u) & RING_MASK;

    x0 = (float)adc_ring[idx0 & RING_MASK];
    x1 = (float)adc_ring[idx1];

    /* 正确线性插值：在 idx0 和 idx0+1 之间插 */
    y = x0 * (1.0f - frac) + x1 * frac;

    if (y < 0.0f)
    {
        y = 0.0f;
    }

    if (y > 4095.0f)
    {
        y = 4095.0f;
    }

    return (uint16_t)(y + 0.5f);
}


/* =========================================================
 * 函数：ADC值转换为DAC值
 *
 * ADC输入和DAC输出都是 0~4095
 * 但是实际模拟电路中中点和幅度可能有偏差
 * 所以这里预留：
 * adc_mid：输入中点修正
 * dac_mid：输出中点修正
 * out_gain：输出增益修正
 * ========================================================= */
uint16_t convert_adc_to_dac(uint16_t adc_val)
{
    float x;
    float y;

    x = (float)adc_val - adc_mid;
    y = dac_mid + out_gain * x;

    if (y < 0.0f)
    {
        y = 0.0f;
    }

    if (y > 4095.0f)
    {
        y = 4095.0f;
    }

    return (uint16_t)(y + 0.5f);
}

