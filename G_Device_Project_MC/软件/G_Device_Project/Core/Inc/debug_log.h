/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    debug_log.h
  * @brief   独立调试日志输出模块 —— 走 USART1(PA9/PA10)，与串口屏USART2协议
  *          物理上完全分开，方便直接用"串口助手"类上位机工具查看纯文本日志。
  *
  *  【2026-07-29 新增背景】用户明确要求"我喜欢串口助手debug调试"。此前
  *  Debug_Printf() 和串口屏协议 HMI_SendCmd() 共用同一个 USART2 发送队列，
  *  调试文本和屏幕的二进制/文本控件协议字节会交织在同一根线上，普通串口
  *  助手打开会看到一堆乱码夹杂着可读文字。现在拆分成两路硬件UART：
  *    USART2 (PA2/PA3) —— 专用给淘晶驰串口屏，波特率115200，见usart.c/display_proto.c
  *    USART1 (PA9/PA10) —— 专用给调试日志，波特率115200(常见串口助手默认档)，见本模块
  *  两路完全独立，互不干扰，可以分别接两个USB转串口模块（或者只接调试口
  *  用于开发阶段，量产/上交时可以不接）。
  *
  *  实现方式：调试日志走 HAL_UART_Transmit()（阻塞方式），不像HMI协议那样
  *  用中断队列。原因：调试日志只在关键节点/异常/交叉验证时才打印，频率低、
  *  单条几十字节，阻塞时间在微秒级，不在2秒时间预算的关键路径上（关键路径
  *  是ADC采集+FFT+谱线提取，这些都不调用本模块）。如果后续发现调试打印
  *  频繁到影响主循环节拍，可以参照 display_proto.c 的队列方式改造成中断/DMA发送。
  *
  *  依赖：app_config.h(APP_DEBUG_UART_BAUDRATE), usart.h(huart1)
  ******************************************************************************
  */
/* USER CODE END Header */
#ifndef __DEBUG_LOG_H__
#define __DEBUG_LOG_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "app_config.h"

/**
  * @brief  初始化调试日志模块（设置默认verbose开关状态）。
  *         必须在 MX_USART1_UART_Init() 执行完之后调用，在 App_Init() 里完成。
  */
void DebugLog_Init(void);

/**
  * @brief  printf风格调试打印，通过独立的USART1阻塞发送，纯文本、无协议
  *         结束符，可以直接在串口助手窗口里看到，不与串口屏协议混线。
  * @note   受 verbose 开关控制：DebugLog_SetVerbose(0) 时本函数直接返回，
  *         不产生任何UART流量，方便正式比赛时减少现场调试噪声/节省时间；
  *         KEY4 按键绑定了 DebugLog_SetVerbose() 的现场切换，见 app_main.c。
  */
void Debug_Printf(const char *fmt, ...);

/**
  * @brief  设置调试详细日志(verbose)开关。
  * @param  on: 0=关闭(Debug_Printf不输出任何内容)，非0=开启
  */
void DebugLog_SetVerbose(uint8_t on);

/**
  * @brief  查询当前verbose开关状态
  */
uint8_t DebugLog_GetVerbose(void);

#ifdef __cplusplus
}
#endif

#endif /* __DEBUG_LOG_H__ */
