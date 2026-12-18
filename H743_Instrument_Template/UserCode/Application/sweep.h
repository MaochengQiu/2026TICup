#ifndef SWEEP_H
#define SWEEP_H

#include <stdint.h>
#include <stdbool.h>

#include "arm_math.h"
#include "phase_gain.h"

#define SWEEP_MAX_POINTS (8U)

typedef enum
{
    SWEEP_IDLE = 0,
    SWEEP_SET_FREQUENCY,
    SWEEP_WAIT_SETTLE,
    SWEEP_ACQUIRE,
    SWEEP_STORE,
    SWEEP_NEXT,
    SWEEP_FINISHED,
    SWEEP_ERROR
} SweepState;

typedef enum
{
    SWEEP_EVENT_NONE = 0,
    SWEEP_EVENT_POINT_READY,
    SWEEP_EVENT_FINISHED,
    SWEEP_EVENT_ERROR
} SweepEvent;

typedef struct
{
    bool valid;

    uint32_t point_index;
    uint32_t valid_block_count;
    uint32_t retry_count;

    float32_t requested_frequency_hz;
    float32_t actual_frequency_hz;

    float32_t gain_ratio;
    float32_t gain_db;
    float32_t phase_degrees;
    float32_t quality;

} SweepPointResult;

typedef struct
{
    bool initialized;
    bool running;

    SweepState state;

    const float32_t *frequency_table_hz;

    uint32_t point_count;
    uint32_t point_index;

    uint32_t enter_us;
    uint32_t last_sequence;

    uint32_t valid_block_count;
    uint32_t retry_count;

    float32_t requested_frequency_hz;
    float32_t actual_frequency_hz;

    float32_t gain_sum;
    float32_t phase_sine_sum;
    float32_t phase_cosine_sum;
    float32_t quality_sum;

    SweepPointResult latest_point;
    SweepPointResult points[SWEEP_MAX_POINTS];

} SweepContext;

bool Sweep_Init(
    SweepContext *context,
    const float32_t *frequency_table_hz,
    uint32_t point_count);

bool Sweep_Start(
    SweepContext *context,
    uint32_t now_us);

SweepEvent Sweep_Run(
    SweepContext *context,
    uint32_t now_us,
    uint32_t measurement_sequence,
    const PhaseGainResult *measurement);

SweepState Sweep_GetState(
    const SweepContext *context);

const SweepPointResult *Sweep_GetLatestPoint(
    const SweepContext *context);

#endif
