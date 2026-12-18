#ifndef BSP_DEBUG_UART_H
#define BSP_DEBUG_UART_H

#include <stdint.h>
#include <stddef.h>

/*
 * 调试串口底层使用USART2。
 *
 * 只允许在主循环调用，
 * 禁止在ADC/DMA中断回调中调用。
 */

int BSP_DebugUART_Send(const uint8_t *data,
                       uint16_t length);

int BSP_DebugUART_SendString(const char *text);

int BSP_DebugUART_Printf(const char *format, ...);

#endif
