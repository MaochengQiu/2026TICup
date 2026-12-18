#ifndef DIGITAL_PLL_H
#define DIGITAL_PLL_H

#include <stdint.h>
#include <stdbool.h>

#include "arm_math.h"

typedef struct
{
    bool initialized;
    bool locked;

    uint32_t lock_count;
    uint32_t invalid_count;

    /*
     * 当前NCO相位，范围0～2π。
     */
    float32_t phase_rad;

    /*
     * 来自FLL的中心频率。
     */
    float32_t reference_frequency_hz;

    /*
     * PLL积分器修正量，单位rad/sample。
     */
    float32_t frequency_correction_rad;

    float32_t frequency_hz;

} DigitalPLLState;

typedef struct
{
    bool valid;
    bool input_valid;

    bool initialized;
    bool locked;

    bool just_locked;
    bool just_unlocked;

    uint32_t lock_count;
    uint32_t invalid_count;

    float32_t input_rms_v;

    float32_t reference_frequency_hz;
    float32_t frequency_hz;
    float32_t frequency_error_hz;

    /*
     * 当前NCO相位。
     */
    float32_t phase_rad;
    float32_t phase_deg;

    /*
     * 输入基波相位与NCO相位之间的误差。
     */
    float32_t phase_error_rad;
    float32_t phase_error_deg;

    /*
     * 0～1。
     */
    float32_t quality;

} DigitalPLLResult;

bool DigitalPLL_Init(
    DigitalPLLState *state);

bool DigitalPLL_ProcessBlock(
    DigitalPLLState *state,
    const uint16_t *samples,
    uint32_t sample_count,
    uint32_t sample_rate_hz,
    float32_t volts_per_code,
    bool reference_valid,
    float32_t reference_frequency_hz,
    DigitalPLLResult *result);

#endif
