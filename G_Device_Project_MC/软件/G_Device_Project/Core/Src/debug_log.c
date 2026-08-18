/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    debug_log.c
  * @brief   独立调试日志输出实现，走 USART1(PA9/PA10)，阻塞方式发送。
  *          详见 debug_log.h 头注释说明设计动机与取舍。
  ******************************************************************************
  */
/* USER CODE END Header */
#include "debug_log.h"
#include "usart.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

#define DEBUG_LOG_LINE_MAX   (200U)
/* 阻塞发送超时（毫秒）：正常情况下115200波特率发送一行200字节远小于这个值，
 * 这里给一个防御性上限，避免调试口万一悬空/对端未连接时把主循环卡死太久。 */
#define DEBUG_LOG_TX_TIMEOUT_MS  (20U)

static volatile uint8_t s_verbose = APP_DEBUG_VERBOSE_DEFAULT;

void DebugLog_Init(void)
{
    s_verbose = APP_DEBUG_VERBOSE_DEFAULT;
}

void DebugLog_SetVerbose(uint8_t on)
{
    s_verbose = (on != 0U) ? 1U : 0U;
}

uint8_t DebugLog_GetVerbose(void)
{
    return s_verbose;
}

void Debug_Printf(const char *fmt, ...)
{
    char buf[DEBUG_LOG_LINE_MAX];
    int len;
    va_list args;

    if (!s_verbose)
    {
        return; /* verbose关闭时不产生任何UART流量 */
    }

    va_start(args, fmt);
    len = vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    if (len <= 0)
    {
        return;
    }
    if ((uint32_t)len > sizeof(buf))
    {
        len = (int)sizeof(buf);
    }

    /* 阻塞发送：调试日志不在测量2秒时间预算的关键路径上，见头注释。
     * 用独立的huart1，不影响huart2(串口屏)的中断发送队列。 */
    (void)HAL_UART_Transmit(&huart1, (uint8_t *)buf, (uint16_t)len, DEBUG_LOG_TX_TIMEOUT_MS);
}
