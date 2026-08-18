#ifndef __DISPLAY_PROTO_H__
#define __DISPLAY_PROTO_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "app_config.h"
#include "measure.h"

void HMI_Init(void);
void HMI_SendCmd(const char *fmt, ...);
void Display_SetFrozen(uint8_t frozen);
void Display_SendPage0(const MeasureResult_t *result, AppTask_t task);
void Display_SendPage1(const MeasureResult_t *result);
void Display_SendPage2(uint32_t dropped_frames, uint32_t copy_us,
                       const MeasureResult_t *result);
uint32_t HMI_GetDroppedCmdCount(void);
uint32_t HMI_GetPendingBytes(void);
void HMI_UART_TxCpltCallback(void);

#ifdef __cplusplus
}
#endif
#endif
