#include "sweep.h"

#include "app_config.h"
#include "dac_generator.h"

#include <stddef.h>
#include <string.h>
#include <math.h>

#define SWEEP_PI \
    (3.14159265358979323846f)

#define SWEEP_RAD_TO_DEG \
    (57.2957795130823208768f)

static float32_t Sweep_AbsFloat(
    float32_t value)
{
    return (value < 0.0f) ?
        -value : value;
}

static float32_t Sweep_MaxFloat(
    float32_t a,
    float32_t b)
{
    return (a > b) ? a : b;
}

static void Sweep_ResetAccumulator(
    SweepContext *context)
{
    context->last_sequence = 0U;
    context->valid_block_count = 0U;

    context->gain_sum = 0.0f;
    context->phase_sine_sum = 0.0f;
    context->phase_cosine_sum = 0.0f;
    context->quality_sum = 0.0f;
}

static bool Sweep_MeasurementAccepted(
    const SweepContext *context,
    const PhaseGainResult *measurement)
{
    float32_t allowed_error_hz;

    if ((measurement == NULL) ||
        (!measurement->valid) ||
        (measurement->quality <
         APP_SWEEP_MIN_QUALITY) ||
        (!(measurement->gain_ratio > 0.0f)))
    {
        return false;
    }

    allowed_error_hz =
        Sweep_MaxFloat(
            APP_SWEEP_MIN_FREQ_ERROR_HZ,
            context->actual_frequency_hz *
                APP_SWEEP_MAX_FREQ_ERROR_RATIO);

    if ((Sweep_AbsFloat(
             measurement->
                 channel1_frequency_hz -
             context->
                 actual_frequency_hz) >
         allowed_error_hz) ||
        (Sweep_AbsFloat(
             measurement->
                 channel2_frequency_hz -
             context->
                 actual_frequency_hz) >
         allowed_error_hz))
    {
        return false;
    }

    return true;
}

static void Sweep_StoreCurrentPoint(
    SweepContext *context)
{
    SweepPointResult *result;

    float32_t inverse_count;

    result =
        &context->points[
            context->point_index];

    memset(
        result,
        0,
        sizeof(*result));

    result->point_index =
        context->point_index;

    result->valid_block_count =
        context->valid_block_count;

    result->retry_count =
        context->retry_count;

    result->requested_frequency_hz =
        context->requested_frequency_hz;

    result->actual_frequency_hz =
        context->actual_frequency_hz;

    if (context->valid_block_count >=
        APP_SWEEP_VALID_BLOCKS_PER_POINT)
    {
        inverse_count =
            1.0f /
            (float32_t)
                context->valid_block_count;

        result->gain_ratio =
            context->gain_sum *
            inverse_count;

        result->phase_degrees =
            atan2f(
                context->phase_sine_sum,
                context->phase_cosine_sum) *
            SWEEP_RAD_TO_DEG;

        result->quality =
            context->quality_sum *
            inverse_count;

        if (result->gain_ratio > 0.0f)
        {
            result->gain_db =
                20.0f *
                log10f(
                    result->gain_ratio);

            result->valid = true;
        }
    }

    context->latest_point =
        *result;
}

bool Sweep_Init(
    SweepContext *context,
    const float32_t *frequency_table_hz,
    uint32_t point_count)
{
    uint32_t i;

    if ((context == NULL) ||
        (frequency_table_hz == NULL) ||
        (point_count == 0U) ||
        (point_count > SWEEP_MAX_POINTS) ||
        (APP_SWEEP_SETTLE_TIME_US == 0U) ||
        (APP_SWEEP_ACQUIRE_TIMEOUT_US == 0U) ||
        (APP_SWEEP_VALID_BLOCKS_PER_POINT == 0U) ||
        (APP_SWEEP_MIN_QUALITY < 0.0f) ||
        (APP_SWEEP_MIN_QUALITY > 1.0f) ||
        (APP_SWEEP_MAX_FREQ_ERROR_RATIO <=
         0.0f) ||
        (APP_SWEEP_MIN_FREQ_ERROR_HZ <=
         0.0f))
    {
        return false;
    }

    for (i = 0U;
         i < point_count;
         ++i)
    {
        if ((frequency_table_hz[i] <
             APP_DAC_MIN_FREQUENCY_HZ) ||
            (frequency_table_hz[i] >
             APP_DAC_MAX_FREQUENCY_HZ))
        {
            return false;
        }
    }

    memset(
        context,
        0,
        sizeof(*context));

    context->frequency_table_hz =
        frequency_table_hz;

    context->point_count =
        point_count;

    context->state =
        SWEEP_IDLE;

    context->initialized = true;

    return true;
}

bool Sweep_Start(
    SweepContext *context,
    uint32_t now_us)
{
    if ((context == NULL) ||
        (!context->initialized))
    {
        return false;
    }

    memset(
        context->points,
        0,
        sizeof(context->points));

    memset(
        &context->latest_point,
        0,
        sizeof(context->latest_point));

    context->point_index = 0U;
    context->retry_count = 0U;
    context->enter_us = now_us;

    Sweep_ResetAccumulator(
        context);

    context->state =
        SWEEP_SET_FREQUENCY;

    context->running = true;

    return true;
}

SweepEvent Sweep_Run(
    SweepContext *context,
    uint32_t now_us,
    uint32_t measurement_sequence,
    const PhaseGainResult *measurement)
{
    float32_t phase_radians;

    if ((context == NULL) ||
        (!context->initialized))
    {
        return SWEEP_EVENT_ERROR;
    }

    switch (context->state)
    {
        case SWEEP_IDLE:
        case SWEEP_FINISHED:
        case SWEEP_ERROR:
        {
            return SWEEP_EVENT_NONE;
        }

        case SWEEP_SET_FREQUENCY:
        {
            context->requested_frequency_hz =
                context->frequency_table_hz[
                    context->point_index];

            if (!DACGenerator_StartSine(
                    context->
                        requested_frequency_hz,
                    APP_DAC_DEFAULT_AMPLITUDE_VPP,
                    APP_DAC_DEFAULT_OFFSET_V))
            {
                context->running = false;
                context->state =
                    SWEEP_ERROR;

                return SWEEP_EVENT_ERROR;
            }

            context->actual_frequency_hz =
                DACGenerator_GetActualFrequencyHz();

            if (!(context->
                    actual_frequency_hz > 0.0f))
            {
                context->running = false;
                context->state =
                    SWEEP_ERROR;

                return SWEEP_EVENT_ERROR;
            }

            Sweep_ResetAccumulator(
                context);

            context->enter_us = now_us;

            context->state =
                SWEEP_WAIT_SETTLE;

            return SWEEP_EVENT_NONE;
        }

        case SWEEP_WAIT_SETTLE:
        {
            if ((uint32_t)(
                    now_us -
                    context->enter_us) >=
                APP_SWEEP_SETTLE_TIME_US)
            {
                /*
                 * Ignore the measurement that existed
                 * before the settling interval ended.
                 */
                context->last_sequence =
                    measurement_sequence;

                context->enter_us = now_us;

                context->state =
                    SWEEP_ACQUIRE;
            }

            return SWEEP_EVENT_NONE;
        }

        case SWEEP_ACQUIRE:
        {
            if ((uint32_t)(
                    now_us -
                    context->enter_us) >=
                APP_SWEEP_ACQUIRE_TIMEOUT_US)
            {
                if (context->retry_count <
                    APP_SWEEP_MAX_RETRIES)
                {
                    context->retry_count++;

                    context->state =
                        SWEEP_SET_FREQUENCY;
                }
                else
                {
                    /*
                     * Store an invalid point and move on.
                     * Never remain in an endless loop.
                     */
                    context->state =
                        SWEEP_STORE;
                }

                return SWEEP_EVENT_NONE;
            }

            /*
             * Consume every ADC result at most once.
             */
            if (measurement_sequence ==
                context->last_sequence)
            {
                return SWEEP_EVENT_NONE;
            }

            context->last_sequence =
                measurement_sequence;

            if (!Sweep_MeasurementAccepted(
                    context,
                    measurement))
            {
                return SWEEP_EVENT_NONE;
            }

            context->gain_sum +=
                measurement->gain_ratio;

            phase_radians =
                measurement->
                    phase_lag_degrees *
                SWEEP_PI /
                180.0f;

            /*
             * Circular averaging prevents errors near
             * -180/+180 degrees.
             */
            context->phase_sine_sum +=
                sinf(phase_radians);

            context->phase_cosine_sum +=
                cosf(phase_radians);

            context->quality_sum +=
                measurement->quality;

            context->valid_block_count++;

            if (context->valid_block_count >=
                APP_SWEEP_VALID_BLOCKS_PER_POINT)
            {
                context->state =
                    SWEEP_STORE;
            }

            return SWEEP_EVENT_NONE;
        }

        case SWEEP_STORE:
        {
            Sweep_StoreCurrentPoint(
                context);

            context->state =
                SWEEP_NEXT;

            return SWEEP_EVENT_POINT_READY;
        }

        case SWEEP_NEXT:
        {
            if ((context->point_index + 1U) >=
                context->point_count)
            {
                context->running = false;

                context->state =
                    SWEEP_FINISHED;

                return SWEEP_EVENT_FINISHED;
            }

            context->point_index++;
            context->retry_count = 0U;

            context->state =
                SWEEP_SET_FREQUENCY;

            return SWEEP_EVENT_NONE;
        }

        default:
        {
            context->running = false;

            context->state =
                SWEEP_ERROR;

            return SWEEP_EVENT_ERROR;
        }
    }
}

SweepState Sweep_GetState(
    const SweepContext *context)
{
    if (context == NULL)
    {
        return SWEEP_ERROR;
    }

    return context->state;
}

const SweepPointResult *Sweep_GetLatestPoint(
    const SweepContext *context)
{
    if (context == NULL)
    {
        return NULL;
    }

    return &context->latest_point;
}
