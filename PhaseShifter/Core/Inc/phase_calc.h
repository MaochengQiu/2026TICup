#ifndef PHASE_CALC_H
#define PHASE_CALC_H

#include <stdint.h>

/* =========================================================
 * 系统核心参数
 * ========================================================= */

/* ADC 和 DAC 的采样率：1 MHz
 * 也就是 1 秒采 1000000 个点，1 个点 = 1 us
 */
#define FS_HZ           1000000.0f

/* ADC 环形缓存大小
 * 必须是 2 的整数次方，方便用 & 做取模
 * 65536 点在 1MSPS 下相当于保存 65.536 ms 的历史波形
 */
#define RING_SIZE       131072u
#define RING_MASK       (RING_SIZE - 1u)

/* DAC DMA 缓冲区大小 */
#define DAC_BUF_SIZE    512u
#define DAC_HALF        256u

/* 整数周期延迟
 * 这个非常重要：
 * 我们不直接延迟 0~1 个周期，而是延迟 3~4 个周期
 * 这样永远读取“过去”的数据，不需要预测未来
 */
#define DELAY_N         8.0f

/* 校准频点数量 */
#define CAL_POINTS      6u

/* ADC DMA 小缓冲区 */
#define ADC_DMA_SIZE    256u
#define ADC_DMA_HALF    128u

/* =========================================================
 * 全局控制变量
 * 这些变量定义在 phase_calc.c
 * ========================================================= */

/* 当前设定相位，单位：度
 * 默认先用 180 度，方便后面先拿基本分
 */
//extern float phase_set_deg;

extern volatile float phase_set_deg;

/* 输出增益
 * 后面如果 DAC 输出经过模拟电路后幅度偏大/偏小，可以调它
 */
extern float out_gain;

/* ADC 输入中点，12位ADC理论中点是2048 */
extern float adc_mid;

/* DAC 输出中点，12位DAC理论中点是2048 */
extern float dac_mid;

/* 全局时间校准，单位：us
 * 后面用示波器测 AD/DA/模拟链路固定延时后再改
 */
extern float global_time_cal_us;

/* 校准频点表 */
extern float cal_freq[CAL_POINTS];

/* 各频点相位补偿表，单位：度 */
extern float cal_phase[CAL_POINTS];

/* =========================================================
 * 函数声明
 * ========================================================= */

/* 根据当前频率查相位补偿 */
float get_phase_cal(float f);

/* 计算需要延迟多少个采样点 */
float calc_delay_samples(float f, float phase_deg);

/* 从 ADC 环形缓存中按小数位置读取波形 */
uint16_t ring_read_interp(float read_pos);

/* ADC 数值转换为 DAC 数值 */
uint16_t convert_adc_to_dac(uint16_t adc_val);

#endif /* PHASE_CALC_H */

