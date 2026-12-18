#include "digital_pll.h"

#include "app_config.h"

#include <stddef.h>
#include <string.h>
#include <math.h>

#define DIGITAL_PLL_PI \
    (3.14159265358979323846f)

#define DIGITAL_PLL_TWO_PI \
    (6.28318530717958647692f)

#define DIGITAL_PLL_RAD_TO_DEG \
    (57.2957795130823208768f)

#define DIGITAL_PLL_SQRT_TWO \
    (1.4142135623730950488f)

static float32_t DigitalPLL_AbsFloat(
    float32_t value)
{
    if (value < 0.0f)
    {
        return -value;
    }

    return value;
}

static float32_t DigitalPLL_ClampFloat(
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

static float32_t DigitalPLL_WrapPhase(
    float32_t phase_rad)
{
    while (phase_rad >=
           DIGITAL_PLL_TWO_PI)
    {
        phase_rad -=
            DIGITAL_PLL_TWO_PI;
    }

    while (phase_rad < 0.0f)
    {
        phase_rad +=
            DIGITAL_PLL_TWO_PI;
    }

    return phase_rad;
}

static void DigitalPLL_CopyState(
    const DigitalPLLState *state,
    DigitalPLLResult *result)
{
    result->initialized =
        state->initialized;

    result->locked =
        state->locked;

    result->lock_count =
        state->lock_count;

    result->invalid_count =
        state->invalid_count;

    result->reference_frequency_hz =
        state->reference_frequency_hz;

    result->frequency_hz =
        state->frequency_hz;

    result->phase_rad =
        state->phase_rad;

    result->phase_deg =
        state->phase_rad *
        DIGITAL_PLL_RAD_TO_DEG;
}

bool DigitalPLL_Init(
    DigitalPLLState *state)
{
    if (state == NULL)
    {
        return false;
    }

    if ((APP_DPLL_MIN_FREQUENCY_HZ <=
         0.0f) ||
        (APP_DPLL_MAX_FREQUENCY_HZ <=
         APP_DPLL_MIN_FREQUENCY_HZ) ||
        (APP_DPLL_LOOP_BANDWIDTH_HZ <=
         0.0f) ||
        (APP_DPLL_DAMPING <= 0.0f) ||
        (APP_DPLL_MAX_CORRECTION_HZ <=
         0.0f) ||
        (APP_DPLL_LOCK_COUNT == 0U) ||
        (APP_DPLL_INVALID_LIMIT == 0U))
    {
        return false;
    }

    memset(
        state,
        0,
        sizeof(*state));

    return true;
}

bool DigitalPLL_ProcessBlock(
    DigitalPLLState *state,
    const uint16_t *samples,
    uint32_t sample_count,
    uint32_t sample_rate_hz,
    float32_t volts_per_code,
    bool reference_valid,
    float32_t reference_frequency_hz,
    DigitalPLLResult *result)
{
    bool was_locked;
    bool input_valid;

    uint32_t i;

    float32_t code_mean;
    float32_t code_sum;

    float32_t centered_code;
    float32_t sample_v;
    float32_t square_sum;
    float32_t input_rms_v;
    float32_t normalization;

    float32_t loop_natural_rad;
    float32_t proportional_gain;
    float32_t integral_gain;

    float32_t reference_omega;
    float32_t maximum_correction_rad;

    float32_t normalized_input;
    float32_t phase_detector;
    float32_t phase_detector_sum;

    float32_t phase_error_normalized;
    float32_t phase_error_rad;
    float32_t phase_error_deg;

    float32_t frequency_error_hz;

    float32_t phase_quality;
    float32_t frequency_quality;

    float32_t reference_change_hz;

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

    input_valid =
        (samples != NULL) &&
        (sample_count > 0U) &&
        (sample_rate_hz > 0U) &&
        (volts_per_code > 0.0f) &&
        reference_valid &&
        (reference_frequency_hz >=
         APP_DPLL_MIN_FREQUENCY_HZ) &&
        (reference_frequency_hz <=
         APP_DPLL_MAX_FREQUENCY_HZ);

    /*
     * 先计算块均值和交流RMS。
     */
    code_sum = 0.0f;

    if (input_valid)
    {
        for (i = 0U;
             i < sample_count;
             ++i)
        {
            code_sum +=
                (float32_t)samples[i];
        }

        code_mean =
            code_sum /
            (float32_t)sample_count;

        square_sum = 0.0f;

        for (i = 0U;
             i < sample_count;
             ++i)
        {
            centered_code =
                (float32_t)samples[i] -
                code_mean;

            sample_v =
                centered_code *
                volts_per_code;

            square_sum +=
                sample_v *
                sample_v;
        }

        input_rms_v =
            sqrtf(
                square_sum /
                (float32_t)sample_count);

        if (input_rms_v <
            APP_DPLL_MIN_INPUT_RMS_V)
        {
            input_valid = false;
        }
    }
    else
    {
        code_mean = 0.0f;
        input_rms_v = 0.0f;
    }

    result->input_valid =
        input_valid;

    result->input_rms_v =
        input_rms_v;

    /*
     * 当前块无效。
     */
    if (!input_valid)
    {
        state->lock_count = 0U;

        if (state->invalid_count <
            APP_DPLL_INVALID_LIMIT)
        {
            state->invalid_count++;
        }

        if (state->invalid_count >=
            APP_DPLL_INVALID_LIMIT)
        {
            state->initialized = false;
            state->locked = false;

            state->
                frequency_correction_rad =
                0.0f;
        }

        result->valid =
            state->initialized;

        result->just_unlocked =
            was_locked &&
            (!state->locked);

        DigitalPLL_CopyState(
            state,
            result);

        return true;
    }

    state->invalid_count = 0U;

    /*
     * 第一次有效输入。
     */
    if (!state->initialized)
    {
        state->initialized = true;
        state->locked = false;

        state->lock_count = 0U;

        state->phase_rad = 0.0f;

        state->reference_frequency_hz =
            reference_frequency_hz;

        state->
            frequency_correction_rad =
            0.0f;

        state->frequency_hz =
            reference_frequency_hz;
    }
    else
    {
        reference_change_hz =
            DigitalPLL_AbsFloat(
                reference_frequency_hz -
                state->
                    reference_frequency_hz);

        /*
         * FLL参考频率发生明显阶跃，
         * PLL重新捕获，但保持相位连续。
         */
        if (reference_change_hz >
            APP_DPLL_REFERENCE_JUMP_HZ)
        {
            state->locked = false;
            state->lock_count = 0U;

            state->
                frequency_correction_rad =
                0.0f;
        }

        state->reference_frequency_hz =
            reference_frequency_hz;
    }

    /*
     * 二阶Type-II PLL系数。
     *
     * 归一化正弦鉴相器增益约为0.5，
     * 因此比例和积分系数中包含补偿。
     */
    loop_natural_rad =
        DIGITAL_PLL_TWO_PI *
        APP_DPLL_LOOP_BANDWIDTH_HZ /
        (float32_t)sample_rate_hz;

    proportional_gain =
        4.0f *
        APP_DPLL_DAMPING *
        loop_natural_rad;

    integral_gain =
        2.0f *
        loop_natural_rad *
        loop_natural_rad;

    reference_omega =
        DIGITAL_PLL_TWO_PI *
        state->reference_frequency_hz /
        (float32_t)sample_rate_hz;

    maximum_correction_rad =
        DIGITAL_PLL_TWO_PI *
        APP_DPLL_MAX_CORRECTION_HZ /
        (float32_t)sample_rate_hz;

    /*
     * 使用交流RMS将正弦峰值归一化到约1。
     */
    normalization =
        1.0f /
        (input_rms_v *
         DIGITAL_PLL_SQRT_TWO);

    phase_detector_sum = 0.0f;

    for (i = 0U;
         i < sample_count;
         ++i)
    {
        centered_code =
            (float32_t)samples[i] -
            code_mean;

        sample_v =
            centered_code *
            volts_per_code;

        normalized_input =
            sample_v *
            normalization;

        /*
         * 防止削顶、脉冲和瞬态产生过大环路冲击。
         */
        normalized_input =
            DigitalPLL_ClampFloat(
                normalized_input,
                -2.0f,
                2.0f);

        /*
         * 输入近似sin，
         * NCO使用cos进行正交鉴相。
         */
        phase_detector =
            normalized_input *
            arm_cos_f32(
                state->phase_rad);

        phase_detector_sum +=
            phase_detector;

        state->
            frequency_correction_rad +=
            integral_gain *
            phase_detector;

        state->
            frequency_correction_rad =
            DigitalPLL_ClampFloat(
                state->
                    frequency_correction_rad,
                -maximum_correction_rad,
                maximum_correction_rad);

        state->phase_rad +=
            reference_omega +
            state->
                frequency_correction_rad +
            proportional_gain *
            phase_detector;

        state->phase_rad =
            DigitalPLL_WrapPhase(
                state->phase_rad);
    }

    phase_error_normalized =
        2.0f *
        phase_detector_sum /
        (float32_t)sample_count;

    phase_error_normalized =
        DigitalPLL_ClampFloat(
            phase_error_normalized,
            -1.0f,
            1.0f);

    phase_error_rad =
        asinf(
            phase_error_normalized);

    phase_error_deg =
        phase_error_rad *
        DIGITAL_PLL_RAD_TO_DEG;

    state->frequency_hz =
        (reference_omega +
         state->
             frequency_correction_rad) *
        (float32_t)sample_rate_hz /
        DIGITAL_PLL_TWO_PI;

    frequency_error_hz =
        state->frequency_hz -
        state->reference_frequency_hz;

    /*
     * 已锁定时使用较宽的失锁门限。
     */
    if (state->locked &&
        ((DigitalPLL_AbsFloat(
              phase_error_deg) >
          APP_DPLL_UNLOCK_PHASE_ERROR_DEG) ||
         (DigitalPLL_AbsFloat(
              frequency_error_hz) >
          APP_DPLL_UNLOCK_FREQUENCY_ERROR_HZ)))
    {
        state->locked = false;
        state->lock_count = 0U;
    }

    /*
     * 连续满足锁定条件。
     */
    if ((DigitalPLL_AbsFloat(
             phase_error_deg) <=
         APP_DPLL_LOCK_PHASE_ERROR_DEG) &&
        (DigitalPLL_AbsFloat(
             frequency_error_hz) <=
         APP_DPLL_LOCK_FREQUENCY_ERROR_HZ))
    {
        if (state->lock_count <
            APP_DPLL_LOCK_COUNT)
        {
            state->lock_count++;
        }
    }
    else
    {
        state->lock_count = 0U;
    }

    if (state->lock_count >=
        APP_DPLL_LOCK_COUNT)
    {
        state->locked = true;
    }

    phase_quality =
        1.0f -
        DigitalPLL_AbsFloat(
            phase_error_deg) /
        APP_DPLL_UNLOCK_PHASE_ERROR_DEG;

    frequency_quality =
        1.0f -
        DigitalPLL_AbsFloat(
            frequency_error_hz) /
        APP_DPLL_UNLOCK_FREQUENCY_ERROR_HZ;

    phase_quality =
        DigitalPLL_ClampFloat(
            phase_quality,
            0.0f,
            1.0f);

    frequency_quality =
        DigitalPLL_ClampFloat(
            frequency_quality,
            0.0f,
            1.0f);

    if (phase_quality <
        frequency_quality)
    {
        result->quality =
            phase_quality;
    }
    else
    {
        result->quality =
            frequency_quality;
    }

    if (!state->locked)
    {
        result->quality *=
            0.75f;
    }

    result->valid = true;

    result->phase_error_rad =
        phase_error_rad;

    result->phase_error_deg =
        phase_error_deg;

    result->frequency_error_hz =
        frequency_error_hz;

    result->just_locked =
        (!was_locked) &&
        state->locked;

    result->just_unlocked =
        was_locked &&
        (!state->locked);

    DigitalPLL_CopyState(
        state,
        result);

    return true;
}
