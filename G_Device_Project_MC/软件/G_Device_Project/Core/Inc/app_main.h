/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    app_main.h
  * @brief   应用层总状态机对外接口：App_Init() / App_Run()
  *
  *  App_Init() 在 main.c 的 "USER CODE 2" 区域调用一次；
  *  App_Run()  在 main.c 的 "USER CODE WHILE" 主循环里每次调用一次，
  *  内部完全非阻塞（不使用HAL_Delay），靠 HAL_GetTick() 提供的1ms节拍
  *  做超时/刷新周期判断。
  *
  *  状态机：IDLE -> CAPTURING -> ANALYZING -> DISPLAY -> (循环回CAPTURING)
  *  这样设计使得设备在没有用户操作的情况下也会持续刷新测量结果，
  *  KEY3(复位测量)的作用是"立即打断当前流程，重新开始一次2秒计时的采集"。
  *
  *  依赖：signal_capture.h, fft_engine.h, measure.h, display_proto.h, hmi_input.h
  ******************************************************************************
  */
/* USER CODE END Header */
#ifndef __APP_MAIN_H__
#define __APP_MAIN_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "app_config.h"

typedef enum
{
    APP_STATE_IDLE = 0,
    APP_STATE_CAPTURING,
    APP_STATE_ANALYZING,
    APP_STATE_DISPLAY
} AppState_t;

/**
  * @brief  应用层初始化：依次初始化 采集/FFT表/显示队列/按键，并启动第一次采集。
  * @retval 1: 初始化成功  0: 失败（ADC/DMA启动失败等），main.c应调用Error_Handler()
  */
uint8_t App_Init(void);

/**
  * @brief  应用层主循环驱动函数，非阻塞，main.c的while(1)里每次循环调用一次。
  */
void App_Run(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_MAIN_H__ */
