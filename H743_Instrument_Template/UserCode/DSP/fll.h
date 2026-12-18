#ifndef FLL_H
#define FLL_H

#include <stdint.h>
#include <stdbool.h>

#include "arm_math.h"

/*
 * 块级频率跟踪环状态。
 *
 * FLL模块只接收普通数值，
 * 不直接依赖Measurement层的FrequencyResult，
 * 避免DSP层反向依赖Measurement层。
 */
typedef struct
{
    bool initialized;
    bool locked;

    uint32_t last_timestamp_us;

    uint32_t lock_good_count;
    uint32_t invalid_count;

    float32_t tracked_frequency_hz;
    float32_t frequency_rate_hz_per_s;

} FLLState;

typedef struct
{
    /*
     * valid表示当前仍有可使用的跟踪结果。
     */
    bool valid;

    bool initialized;
    bool locked;
    bool measurement_valid;

    bool just_locked;
    bool just_unlocked;

    uint32_t lock_good_count;
    uint32_t invalid_count;

    float32_t measured_frequency_hz;
    float32_t tracked_frequency_hz;

    /*
     * 测量频率减去跟踪频率。
     */
    float32_t tracking_error_hz;

    /*
     * 估计频率变化率。
     */
    float32_t frequency_rate_hz_per_s;

    float32_t update_interval_s;

    /*
     * 0～1。
     */
    float32_t quality;

} FLLResult;

bool FLL_Init(
    FLLState *state);

bool FLL_Update(
    FLLState *state,
    bool measurement_valid,
    float32_t measured_frequency_hz,
    float32_t measurement_quality,
    uint32_t timestamp_us,
    FLLResult *result);

#endif
