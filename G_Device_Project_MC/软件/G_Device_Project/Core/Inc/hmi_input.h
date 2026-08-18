/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    hmi_input.h
  * @brief   TJC virtual-button frame receiver and event queue.
  ******************************************************************************
  */
/* USER CODE END Header */
#ifndef __HMI_INPUT_H__
#define __HMI_INPUT_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "app_config.h"

typedef enum
{
    KEY_NONE = 0,
    KEY_1, /* 1 cycle: A5 5A 01 01 0D 0A */
    KEY_2, /* 3 cycles: A5 5A 01 03 0D 0A */
    KEY_3, /* freeze:   A5 5A 02 01 0D 0A */
    KEY_4  /* zero cal: A5 5A 03 01 0D 0A */
} KeyId_t;

void HmiInput_Init(void);
void HmiInput_Scan(void);
KeyId_t HmiInput_GetEvent(void);
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart);

#ifdef __cplusplus
}
#endif

#endif /* __HMI_INPUT_H__ */
