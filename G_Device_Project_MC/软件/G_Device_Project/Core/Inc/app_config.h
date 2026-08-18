#ifndef __APP_CONFIG_H__
#define __APP_CONFIG_H__

#ifdef __cplusplus
extern "C" {
#endif

#ifdef HOST_TEST
#include <stdint.h>
#else
#include "main.h"
#include <stdint.h>
#endif

typedef float float32_t;

/* Sampling/FFT profile. Main profile stays inside the practical single-ADC
 * operating envelope and still exceeds the required 500 Hz resolution. */
#define APP_TIM3_CLK_HZ_ASSUMED     (240000000UL)
#define APP_FS_PROFILE_MAIN         (0)
#define APP_FS_PROFILE_SAFE         (1)
#define APP_FS_PROFILE              (APP_FS_PROFILE_MAIN)

#if (APP_FS_PROFILE == APP_FS_PROFILE_MAIN)
#define APP_TIM3_PSC_VALUE          (0U)
#define APP_TIM3_ARR_VALUE          (149U)      /* 240 MHz / 150 = 1.6 MS/s; board-validated */
#define APP_N_FFT                   (8192U)
#else
#define APP_TIM3_PSC_VALUE          (0U)
#define APP_TIM3_ARR_VALUE          (119U)      /* 2.0 MS/s */
#define APP_N_FFT                   (4096U)
#endif

#define APP_FS_HZ  ((float32_t)APP_TIM3_CLK_HZ_ASSUMED / \
                    ((float32_t)(APP_TIM3_PSC_VALUE + 1U) * \
                     (float32_t)(APP_TIM3_ARR_VALUE + 1U)))
#define APP_DELTA_F_HZ              (APP_FS_HZ / (float32_t)APP_N_FFT)

#define APP_ADC_RESOLUTION_BITS     (12U)
#define APP_ADC_FULL_SCALE_CODE     ((1U << APP_ADC_RESOLUTION_BITS) - 1U)
#define APP_ADC_MID_CODE            (APP_ADC_FULL_SCALE_CODE / 2U)
#define APP_ADC_VREF_VOLT           (3.3f)
#define APP_ADC_CODE_TO_VOLT(code)  ((float32_t)(code) * APP_ADC_VREF_VOLT / \
                                     (float32_t)APP_ADC_FULL_SCALE_CODE)

/* One-shot DMA: a frame is frozen before the CPU begins analysis. */
#define APP_DMA_TOTAL_LEN           (APP_N_FFT)
/* Complete analog-chain forward gain: 0.9765 V/V calibration x 8 hardware amplifier. */
#define APP_FIXED_ANALOG_GAIN       (7.8120f)

/* TJC button-release frame: A5 5A CMD ARG 0D 0A. */
#define APP_HMI_FRAME_HEAD0          (0xA5U)
#define APP_HMI_FRAME_HEAD1          (0x5AU)
#define APP_HMI_FRAME_TAIL0          (0x0DU)
#define APP_HMI_FRAME_TAIL1          (0x0AU)
#define APP_HMI_CMD_CYCLES           (0x01U)
#define APP_HMI_ARG_1_CYCLE          (0x01U)
#define APP_HMI_ARG_3_CYCLES         (0x03U)
#define APP_HMI_CMD_FREEZE           (0x02U)
#define APP_HMI_CMD_ZERO_CAL         (0x03U)
#define APP_HMI_ARG_TRIGGER          (0x01U)
#define APP_HMI_KEY_MIN_INTERVAL_MS  (150U)

typedef enum
{
    APP_PAGE_WAVE = 0,
    APP_PAGE_SPECTRUM = 1,
    APP_PAGE_DIAG = 2
} AppPage_t;

typedef enum
{
    APP_TASK_UA = 1,
    APP_TASK_UB = 2,
    APP_TASK_UB_INTERFERENCE = 3
} AppTask_t;

#define APP_TASK1_BAND_LO_HZ        (10000.0f)
#define APP_TASK1_BAND_HI_HZ        (500000.0f)
#define APP_TASK2_BAND_LO_HZ        (10000.0f)
#define APP_TASK2_BAND_HI_HZ        (500000.0f)
#define APP_TASK3_BAND_LO_HZ        (10000.0f)
#define APP_TASK3_BAND_HI_HZ        (500000.0f)
#define APP_GUARD_BAND_LO_HZ        (700000.0f)
#define APP_TASK_TIMEOUT_MS         (2000UL)

#define APP_WAVEFORM_POINTS         (480U)
#define APP_RECON_ANALYSIS_POINTS   (4096U)
#define APP_MAX_SPECTRUM_LINES      (3U)
#define APP_MAX_PEAK_CANDIDATES     (16U)
#define APP_HMI_REFRESH_HZ          (2U)
#define APP_HMI_REFRESH_PERIOD_MS   (1000U / APP_HMI_REFRESH_HZ)

#define APP_DEBUG_UART_BAUDRATE     (115200U)
#define APP_DEBUG_VERBOSE_DEFAULT   (0U)
#define APP_DEBUG_PRINT_URMS_COMPARE (1U)

#ifdef __cplusplus
}
#endif
#endif
