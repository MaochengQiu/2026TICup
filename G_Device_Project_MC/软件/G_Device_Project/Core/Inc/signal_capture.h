#ifndef __SIGNAL_CAPTURE_H__
#define __SIGNAL_CAPTURE_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "app_config.h"

uint8_t SignalCapture_Init(void);
uint8_t SignalCapture_Start(void);
void SignalCapture_Stop(void);
uint8_t SignalCapture_FetchFrame(uint16_t *out_buf, uint32_t n);
uint32_t SignalCapture_GetDroppedFrames(void);
uint32_t SignalCapture_GetLastCopyUs(void);
uint32_t SignalCapture_GetErrorCount(void);
uint8_t SignalCapture_IsRunning(void);

#ifdef __cplusplus
}
#endif
#endif
