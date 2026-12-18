#include "fll.h"

#include "app_config.h"

#include <stddef.h>
#include <string.h>

static float32_t FLL_AbsFloat(
    float32_t value)
{
    if (value < 0.0f)
    {
        return -value;
    }

    return value;
}

static float32_t FLL_MaxFloat(
    float32_t a,
    float32_t b)
{
    if (a > b)
    {
        return a;
    }

    return b;
}

static float32_t FLL_ClampFloat(
    float32_t value,
    float32_t minimum,
    float32_t maximum)
{
    if (value < minimum)
    {
        return minimum;
    }

    if (value > maximum)
    {
        return maximum;
    }

    return value;
}

static void FLL_CopyStateToResult(
    const FLLState *state,
    FLLResult *result)
{
    result->initialized =
        state->initialized;

    result->locked =
        state->locked;

    result->lock_good_count =
        state->lock_good_count;

    result->invalid_count =
        state->invalid_count;

    result->tracked_frequency_hz =
        state->tracked_frequency_hz;

    result->frequency_rate_hz_per_s =
        state->frequency_rate_hz_per_s;
}

bool FLL_Init(
    FLLState *state)
{
    if (state == NULL)
    {
        return false;
    }

    if ((APP_FLL_MIN_FREQUENCY_HZ <= 0.0f) ||
        (APP_FLL_MAX_FREQUENCY_HZ <=
         APP_FLL_MIN_FREQUENCY_HZ) ||
        (APP_FLL_ACQUIRE_ALPHA <= 0.0f) ||
        (APP_FLL_ACQUIRE_ALPHA > 1.0f) ||
        (APP_FLL_TRACK_ALPHA <= 0.0f) ||
        (APP_FLL_TRACK_ALPHA > 1.0f) ||
        (APP_FLL_RATE_ALPHA <= 0.0f) ||
        (APP_FLL_RATE_ALPHA > 1.0f) ||
        (APP_FLL_LOCK_COUNT == 0U) ||
        (APP_FLL_INVALID_LIMIT == 0U))
    {
        return false;
    }

    memset(
        state,
        0,
        sizeof(*state));

    return true;
}

bool FLL_Update(
    FLLState *state,
    bool measurement_valid,
    float32_t measured_frequency_hz,
    float32_t measurement_quality,
    uint32_t timestamp_us,
    FLLResult *result)
{
    bool usable_measurement;
    bool was_locked;

    uint32_t elapsed_us;

    float32_t update_interval_s;

    float32_t tracking_error;
    float32_t remaining_error;

    float32_t lock_error_limit;
    float32_t unlock_error_limit;

    float32_t alpha;
    float32_t previous_frequency;
    float32_t instantaneous_rate;

    float32_t error_quality;

    if ((state == NULL) ||
        (result == NULL))
    {
        return false;
    }

    memset(
        result,
        0,
        sizeof(*result));

    was_locked =
        state->locked;

    measurement_quality =
        FLL_ClampFloat(
            measurement_quality,
            0.0f,
            1.0f);

    usable_measurement =
        measurement_valid &&
        (measured_frequency_hz >=
         APP_FLL_MIN_FREQUENCY_HZ) &&
        (measured_frequency_hz <=
         APP_FLL_MAX_FREQUENCY_HZ) &&
        (measurement_quality >=
         APP_FLL_MIN_MEASUREMENT_QUALITY);

    result->measurement_valid =
        usable_measurement;

    /*
     * 本次没有可用测频结果。
     */
    if (!usable_measurement)
    {
        state->lock_good_count = 0U;

        if (state->invalid_count <
            APP_FLL_INVALID_LIMIT)
        {
            state->invalid_count++;
        }

        if (state->invalid_count >=
            APP_FLL_INVALID_LIMIT)
        {
            state->initialized = false;
            state->locked = false;

            state->frequency_rate_hz_per_s =
                0.0f;
        }

        result->valid =
            state->initialized;

        result->just_unlocked =
            was_locked &&
            (!state->locked);

        FLL_CopyStateToResult(
            state,
            result);

        return true;
    }

    state->invalid_count = 0U;

    result->measured_frequency_hz =
        measured_frequency_hz;

    /*
     * 第一次得到有效频率：
     * 直接以测量结果作为初始频率。
     */
    if (!state->initialized)
    {
        state->initialized = true;
        state->locked = false;

        state->last_timestamp_us =
            timestamp_us;

        state->lock_good_count = 1U;

        state->tracked_frequency_hz =
            measured_frequency_hz;

        state->frequency_rate_hz_per_s =
            0.0f;

        if (APP_FLL_LOCK_COUNT <= 1U)
        {
            state->locked = true;
        }

        result->valid = true;

        result->tracking_error_hz = 0.0f;
        result->update_interval_s = 0.0f;

        result->quality =
            measurement_quality *
            (state->locked ? 1.0f : 0.75f);

        result->just_locked =
            (!was_locked) &&
            state->locked;

        FLL_CopyStateToResult(
            state,
            result);

        return true;
    }

    elapsed_us =
        timestamp_us -
        state->last_timestamp_us;

    state->last_timestamp_us =
        timestamp_us;

    /*
     * 更新时间异常时重新捕获。
     */
    if ((elapsed_us == 0U) ||
        (elapsed_us >
         APP_FLL_MAX_UPDATE_INTERVAL_US))
    {
        state->locked = false;
        state->lock_good_count = 1U;

        state->tracked_frequency_hz =
            measured_frequency_hz;

        state->frequency_rate_hz_per_s =
            0.0f;

        result->valid = true;
        result->tracking_error_hz = 0.0f;
        result->update_interval_s = 0.0f;

        result->quality =
            measurement_quality * 0.75f;

        result->just_unlocked =
            was_locked;

        FLL_CopyStateToResult(
            state,
            result);

        return true;
    }

    update_interval_s =
        (float32_t)elapsed_us *
        0.000001f;

    tracking_error =
        measured_frequency_hz -
        state->tracked_frequency_hz;

    lock_error_limit =
        FLL_MaxFloat(
            APP_FLL_LOCK_ABS_ERROR_HZ,
            measured_frequency_hz *
            APP_FLL_LOCK_REL_ERROR);

    unlock_error_limit =
        FLL_MaxFloat(
            APP_FLL_UNLOCK_ABS_ERROR_HZ,
            measured_frequency_hz *
            APP_FLL_UNLOCK_REL_ERROR);

    /*
     * 已锁定时出现明显频率跳变，
     * 立即返回捕获状态。
     */
    if (state->locked &&
        (FLL_AbsFloat(tracking_error) >
         unlock_error_limit))
    {
        state->locked = false;
        state->lock_good_count = 0U;

        /*
         * 频率阶跃不能误认为连续扫频，
         * 因此清除旧变化率。
         */
        state->frequency_rate_hz_per_s =
            0.0f;
    }

    if (state->locked)
    {
        alpha =
            APP_FLL_TRACK_ALPHA;
    }
    else
    {
        alpha =
            APP_FLL_ACQUIRE_ALPHA;
    }

    previous_frequency =
        state->tracked_frequency_hz;

    /*
     * 频率误差低通闭环：
     *
     * tracked =
     * tracked + alpha × (measured - tracked)
     */
    state->tracked_frequency_hz +=
        alpha *
        (measured_frequency_hz -
         state->tracked_frequency_hz);

    instantaneous_rate =
        (state->tracked_frequency_hz -
         previous_frequency) /
        update_interval_s;

    state->frequency_rate_hz_per_s +=
        APP_FLL_RATE_ALPHA *
        (instantaneous_rate -
         state->frequency_rate_hz_per_s);

    state->frequency_rate_hz_per_s =
        FLL_ClampFloat(
            state->frequency_rate_hz_per_s,
            -APP_FLL_MAX_RATE_HZ_PER_S,
            APP_FLL_MAX_RATE_HZ_PER_S);

    remaining_error =
        measured_frequency_hz -
        state->tracked_frequency_hz;

    /*
     * 连续满足锁定误差要求后置locked。
     */
    if (FLL_AbsFloat(remaining_error) <=
        lock_error_limit)
    {
        if (state->lock_good_count <
            APP_FLL_LOCK_COUNT)
        {
            state->lock_good_count++;
        }
    }
    else
    {
        state->lock_good_count = 0U;
    }

if (state->lock_good_count >=
    APP_FLL_LOCK_COUNT)
{
    state->locked = true;
}

/*
 * 重新捕获完成后，清除频率阶跃造成的
 * 变化率低通残留。
 *
 * 后续只有锁定状态下的连续频率变化
 * 才会反映在rate输出中。
 */
if ((!was_locked) &&
    state->locked)
{
    state->frequency_rate_hz_per_s =
        0.0f;
}


    error_quality =
        1.0f -
        FLL_AbsFloat(remaining_error) /
        unlock_error_limit;

    error_quality =
        FLL_ClampFloat(
            error_quality,
            0.0f,
            1.0f);

    result->valid = true;

    result->tracking_error_hz =
        remaining_error;

    result->update_interval_s =
        update_interval_s;

    result->quality =
        measurement_quality *
        error_quality;

    if (!state->locked)
    {
        result->quality *= 0.75f;
    }

    result->just_locked =
        (!was_locked) &&
        state->locked;

    result->just_unlocked =
        was_locked &&
        (!state->locked);

    FLL_CopyStateToResult(
        state,
        result);

    return true;
}
