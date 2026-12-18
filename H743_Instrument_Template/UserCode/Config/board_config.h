#ifndef BOARD_CONFIG_H
#define BOARD_CONFIG_H

#include <stdint.h>

/* ================= 系统时钟 ================= */

#define BOARD_CPU_CLOCK_HZ          (480000000UL)
#define BOARD_HCLK_HZ               (240000000UL)

#define BOARD_APB1_CLOCK_HZ         (120000000UL)
#define BOARD_APB2_CLOCK_HZ         (120000000UL)
#define BOARD_APB3_CLOCK_HZ         (120000000UL)
#define BOARD_APB4_CLOCK_HZ         (120000000UL)

/*
 * 当前 APB1、APB2 预分频为 /2，
 * 定时器时钟为 PCLK 的 2 倍。
 */
#define BOARD_TIM2_CLOCK_HZ         (240000000UL)
#define BOARD_TIM5_CLOCK_HZ         (240000000UL)
#define BOARD_TIM6_CLOCK_HZ         (240000000UL)

/* TIM2、TIM5 均预分频到 1 MHz */
#define BOARD_TIMER_BASE_HZ         (1000000UL)

/* ================= ADC 时钟 ================= */

#define BOARD_ADC_KERNEL_CLOCK_HZ   (36000000UL)

/* ================= ADC 通道定义 ================= */

/*
 * CH1:
 * PC4 -> ADC1_INP4
 *
 * CH2:
 * PB1 -> ADC2_INP5
 */
#define BOARD_ADC1_CHANNEL_NUMBER   (4U)
#define BOARD_ADC2_CHANNEL_NUMBER   (5U)

/* ================= ADC 初始换算参数 ================= */

/*
 * 当前板载 VREF+ 默认约等于 3.3 V。
 * 这只是初始换算值，正式测量必须标定。
 */
#define BOARD_ADC_VREF_VOLTS        (3.300000f)
/*
 * DAC1使用VDDA作为参考。
 *
 * 第一版暂按3.3V换算，后续使用万用表或示波器标定。
 */
#define BOARD_DAC_REFERENCE_VOLTAGE_V   (3.300000f)

/*
 * 16 位 ADC 满量程码值：
 * 0 ~ 65535
 */
#define BOARD_ADC_FULL_SCALE_CODE   (65535.0f)

/*
 * 如果模拟前端给双极性信号增加了 1.65 V 偏置，
 * 中心码初值约为 32768。
 *
 * 以后每个通道、每个量程都应有独立 Offset。
 */
#define BOARD_ADC1_OFFSET_CODE      (32768.0f)
#define BOARD_ADC2_OFFSET_CODE      (32768.0f)

#define BOARD_ADC1_SCALE_V_PER_CODE \
    (BOARD_ADC_VREF_VOLTS / BOARD_ADC_FULL_SCALE_CODE)

#define BOARD_ADC2_SCALE_V_PER_CODE \
    (BOARD_ADC_VREF_VOLTS / BOARD_ADC_FULL_SCALE_CODE)

/* ================= 通信预留 ================= */

#define BOARD_SCREEN_BAUDRATE       (115200UL)
#define BOARD_BLUETOOTH_BAUDRATE    (9600UL)
#define BOARD_DEBUG_BAUDRATE        (460800UL)

#endif
