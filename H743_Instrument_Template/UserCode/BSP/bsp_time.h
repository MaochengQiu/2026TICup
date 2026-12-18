#ifndef BSP_TIME_H
#define BSP_TIME_H

#include <stdint.h>
#include <stdbool.h>

/*
 * 启动 TIM5。
 *
 * 前提：
 * TIM5 输入时钟 = 240 MHz
 * PSC = 239
 * 计数频率 = 1 MHz
 */
bool BSP_Time_Init(void);

/*
 * 获取当前微秒计数。
 *
 * TIM5 是 32 位计数器，约 71.6 分钟回绕一次。
 */
uint32_t BSP_Time_GetUs(void);

/*
 * 计算从 start_us 到当前时刻经过的微秒数。
 *
 * 使用 uint32_t 自然回绕运算，
 * 只要单次测量时间小于约 71.6 分钟即可。
 */
uint32_t BSP_Time_ElapsedUs(uint32_t start_us);

/*
 * 判断指定延时是否已经到达。
 *
 * 适合非阻塞状态机。
 */
bool BSP_Time_IsElapsed(uint32_t start_us,
                        uint32_t delay_us);

/*
 * 获取毫秒计数。
 *
 * 由 TIM5 微秒计数换算，不依赖 HAL_GetTick。
 */
uint32_t BSP_Time_GetMs(void);

#endif
