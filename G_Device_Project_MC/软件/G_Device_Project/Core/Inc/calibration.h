#ifndef __CALIBRATION_H__
#define __CALIBRATION_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "app_config.h"

/* Returns the measured forward gain ADC_peak / BNC_peak. */
float32_t Calibration_GetForwardGain(float32_t freq_hz);

/* Converts an ADC-side signed coefficient or peak amplitude to BNC-side volts. */
float32_t Calibration_ApplyGain(float32_t freq_hz, float32_t adc_value_v);

#ifdef __cplusplus
}
#endif
#endif
