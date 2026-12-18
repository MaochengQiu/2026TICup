#include "bsp_debug_uart.h"

#include "usart.h"
#include "stm32h7xx_hal.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define DEBUG_UART_TX_BUFFER_SIZE    384U
#define DEBUG_UART_TIMEOUT_MS        200U

/*
 * 只在主循环调用，所以第一版使用一个静态发送缓冲。
 * 禁止在中断里调用本模块。
 */
static char s_debug_uart_tx_buffer[
    DEBUG_UART_TX_BUFFER_SIZE];

int BSP_DebugUART_Send(const uint8_t *data,
                       uint16_t length)
{
    HAL_StatusTypeDef status;

    if ((data == NULL) || (length == 0U))
    {
        return -1;
    }

    status = HAL_UART_Transmit(&huart2,
                               (uint8_t *)data,
                               length,
                               DEBUG_UART_TIMEOUT_MS);

    return (status == HAL_OK) ? (int)length : -2;
}

int BSP_DebugUART_SendString(const char *text)
{
    size_t length;

    if (text == NULL)
    {
        return -1;
    }

    length = strlen(text);

    if (length > 0xFFFFU)
    {
        return -2;
    }

    return BSP_DebugUART_Send((const uint8_t *)text,
                              (uint16_t)length);
}

int BSP_DebugUART_Printf(const char *format, ...)
{
    va_list arguments;
    int length;

    if (format == NULL)
    {
        return -1;
    }

    va_start(arguments, format);

    length = vsnprintf(s_debug_uart_tx_buffer,
                       sizeof(s_debug_uart_tx_buffer),
                       format,
                       arguments);

    va_end(arguments);

    if (length < 0)
    {
        return -2;
    }

    /*
     * vsnprintf返回“原本想写入的长度”。
     * 超过缓冲区时，只发送实际保留下来的部分。
     */
    if ((uint32_t)length >= sizeof(s_debug_uart_tx_buffer))
    {
        length = sizeof(s_debug_uart_tx_buffer) - 1U;
    }

    return BSP_DebugUART_Send(
        (const uint8_t *)s_debug_uart_tx_buffer,
        (uint16_t)length);
}
