#include "fft_analyzer.h"

#include "app_config.h"

#include "preprocess.h"
#include "window.h"
#include "single_tone_fit.h"

#include <stddef.h>
#include <string.h>
#include <math.h>

#define FFT_ANALYZER_HALF_SIZE \
    (APP_FFT_SIZE / 2U)

#define FFT_ANALYZER_TWO_PI \
    (6.28318530717958647692f)

#define FFT_ANALYZER_LOG_EPSILON \
    (1.0e-20f)

#define FFT_ANALYZER_DENOMINATOR_EPSILON \
    (1.0e-12f)

#define FFT_ANALYZER_ONE_OVER_SQRT_TWO \
    (0.70710678118654752440f)



static arm_rfft_fast_instance_f32
    s_rfft_instance;

/*
 * 未加窗的去直流电压数据。
 *
 * 后面的正弦最小二乘拟合需要使用它。
 */
static float32_t
    s_centered_input[APP_FFT_SIZE];

/*
 * FFT工作输入。
 *
 * 从s_centered_input复制后再乘Hann窗。
 */
static float32_t
    s_fft_input[APP_FFT_SIZE];

static float32_t
    s_fft_output[APP_FFT_SIZE];

static float32_t
    s_hann_window[APP_FFT_SIZE];

static float32_t
    s_amplitude_spectrum[
        APP_FFT_SPECTRUM_BINS];

static WindowInfo s_window_info;

static bool s_initialized = false;

static float32_t FFTAnalyzer_MaxFloat(
    float32_t value,
    float32_t minimum)
{
    if (value < minimum)
    {
        return minimum;
    }

    return value;
}

static float32_t FFTAnalyzer_ClampFloat(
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

static bool FFTAnalyzer_BuildSpectrum(
    float32_t coherent_gain)
{
    uint32_t k;

    float32_t normal_bin_scale;
    float32_t edge_bin_scale;

    if (coherent_gain <= 0.0f)
    {
        return false;
    }

    /*
     * 普通单边频点需要乘2。
     *
     * DC和Nyquist频点不能乘2。
     */
    normal_bin_scale =
        2.0f /
        ((float32_t)APP_FFT_SIZE *
         coherent_gain);

    edge_bin_scale =
        1.0f /
        ((float32_t)APP_FFT_SIZE *
         coherent_gain);

    /*
     * CMSIS fast RFFT打包格式：
     *
     * output[0] = DC实部
     * output[1] = Nyquist实部
     */
    s_amplitude_spectrum[0] =
        fabsf(s_fft_output[0]) *
        edge_bin_scale;

    for (k = 1U;
         k < FFT_ANALYZER_HALF_SIZE;
         ++k)
    {
        float32_t real_part;
        float32_t imaginary_part;
        float32_t magnitude;

        real_part =
            s_fft_output[2U * k];

        imaginary_part =
            s_fft_output[
                2U * k + 1U];

        magnitude =
            sqrtf(
                real_part * real_part +
                imaginary_part *
                imaginary_part);

        s_amplitude_spectrum[k] =
            magnitude *
            normal_bin_scale;
    }

    s_amplitude_spectrum[
        FFT_ANALYZER_HALF_SIZE] =
        fabsf(s_fft_output[1]) *
        edge_bin_scale;

    return true;
}

static void FFTAnalyzer_InterpolatePeak(
    uint32_t peak_bin,
    float32_t *bin_offset,
    float32_t *interpolated_amplitude)
{
    float32_t left;
    float32_t center;
    float32_t right;

    float32_t log_left;
    float32_t log_center;
    float32_t log_right;

    float32_t denominator;
    float32_t offset;
    float32_t log_peak;

    if ((bin_offset == NULL) ||
        (interpolated_amplitude == NULL))
    {
        return;
    }

    *bin_offset = 0.0f;

    *interpolated_amplitude =
        s_amplitude_spectrum[peak_bin];

    if ((peak_bin == 0U) ||
        (peak_bin >=
         FFT_ANALYZER_HALF_SIZE))
    {
        return;
    }

    left =
        FFTAnalyzer_MaxFloat(
            s_amplitude_spectrum[
                peak_bin - 1U],
            FFT_ANALYZER_LOG_EPSILON);

    center =
        FFTAnalyzer_MaxFloat(
            s_amplitude_spectrum[
                peak_bin],
            FFT_ANALYZER_LOG_EPSILON);

    right =
        FFTAnalyzer_MaxFloat(
            s_amplitude_spectrum[
                peak_bin + 1U],
            FFT_ANALYZER_LOG_EPSILON);

    /*
     * 对数幅值三点抛物线只负责给出
     * 正弦拟合的初始频率。
     */
    log_left = logf(left);
    log_center = logf(center);
    log_right = logf(right);

    denominator =
        log_left -
        2.0f * log_center +
        log_right;

    if (fabsf(denominator) <
        FFT_ANALYZER_DENOMINATOR_EPSILON)
    {
        return;
    }

    offset =
        0.5f *
        (log_left - log_right) /
        denominator;

    offset =
        FFTAnalyzer_ClampFloat(
            offset,
            -0.5f,
            0.5f);

    log_peak =
        log_center -
        0.25f *
        (log_left - log_right) *
        offset;

    *bin_offset = offset;

    /*
     * 这个幅值只作为拟合失败时的后备结果。
     */
    *interpolated_amplitude =
        expf(log_peak);
}


static bool FFTAnalyzer_RefinePeak(
    const float32_t *samples,
    uint32_t sample_count,
    float32_t sample_rate_hz,
    float32_t bin_width_hz,
    float32_t initial_frequency_hz,
    float32_t *refined_frequency_hz,
    float32_t *refined_amplitude_volts)
{
    float32_t step_hz;
    float32_t denominator;
    float32_t offset;

    SingleToneFitResult left_fit;
    SingleToneFitResult center_fit;
    SingleToneFitResult right_fit;
    SingleToneFitResult final_fit;

    if ((refined_frequency_hz == NULL) ||
        (refined_amplitude_volts == NULL))
    {
        return false;
    }

    if (APP_FFT_REFINE_STEP_DIVIDER <= 0.0f)
    {
        return false;
    }

    step_hz =
        bin_width_hz /
        APP_FFT_REFINE_STEP_DIVIDER;

    if ((step_hz <= 0.0f) ||
        ((initial_frequency_hz -
          step_hz) <= 0.0f) ||
        ((initial_frequency_hz +
          step_hz) >=
         sample_rate_hz * 0.5f))
    {
        return false;
    }

    if (!SingleToneFit_Calculate(
            samples,
            sample_count,
            sample_rate_hz,
            initial_frequency_hz -
                step_hz,
            &left_fit))
    {
        return false;
    }

    if (!SingleToneFit_Calculate(
            samples,
            sample_count,
            sample_rate_hz,
            initial_frequency_hz,
            &center_fit))
    {
        return false;
    }

    if (!SingleToneFit_Calculate(
            samples,
            sample_count,
            sample_rate_hz,
            initial_frequency_hz +
                step_hz,
            &right_fit))
    {
        return false;
    }

    denominator =
        left_fit.score -
        2.0f * center_fit.score +
        right_fit.score;

    if (fabsf(denominator) <
        FFT_ANALYZER_DENOMINATOR_EPSILON)
    {
        *refined_frequency_hz =
            initial_frequency_hz;

        *refined_amplitude_volts =
            center_fit.amplitude_volts;

        return true;
    }

    offset =
        0.5f *
        (left_fit.score -
         right_fit.score) /
        denominator;

    offset =
        FFTAnalyzer_ClampFloat(
            offset,
            -1.0f,
            1.0f);

    *refined_frequency_hz =
        initial_frequency_hz +
        offset * step_hz;

    if (!SingleToneFit_Calculate(
            samples,
            sample_count,
            sample_rate_hz,
            *refined_frequency_hz,
            &final_fit))
    {
        return false;
    }

    *refined_amplitude_volts =
        final_fit.amplitude_volts;

    return true;
}


bool FFTAnalyzer_Init(void)
{
    arm_status status;

    s_initialized = false;

    memset(
        s_centered_input,
        0,
        sizeof(s_centered_input));

    memset(
        s_fft_input,
        0,
        sizeof(s_fft_input));

    memset(
        s_fft_output,
        0,
        sizeof(s_fft_output));

    memset(
        s_amplitude_spectrum,
        0,
        sizeof(s_amplitude_spectrum));

    if (APP_FFT_SIZE !=
        APP_ADC_BLOCK_SAMPLES)
    {
        return false;
    }

    status =
        arm_rfft_fast_init_f32(
            &s_rfft_instance,
            APP_FFT_SIZE);

    if (status != ARM_MATH_SUCCESS)
    {
        return false;
    }

    if (!Window_GenerateHann(
            s_hann_window,
            APP_FFT_SIZE,
            &s_window_info))
    {
        return false;
    }

    s_initialized = true;

    return true;
}

bool FFTAnalyzer_Calculate(
    const uint16_t *samples,
    uint32_t sample_count,
    uint32_t sample_rate_hz,
    float32_t scale_v_per_code,
    FFTAnalyzerResult *result)
{
    uint32_t k;
    uint32_t search_start_bin;
    uint32_t search_end_bin;
    uint32_t peak_bin;

    float32_t peak_amplitude;
    float32_t peak_bin_offset;
    float32_t interpolated_amplitude;

    float32_t bin_width_hz;
    float32_t initial_frequency_hz;
    float32_t refined_frequency_hz;
    float32_t refined_amplitude_volts;

    PreprocessResult preprocess_result;

    if (result == NULL)
    {
        return false;
    }

    memset(
        result,
        0,
        sizeof(*result));

    if ((!s_initialized) ||
        (samples == NULL) ||
        (sample_count != APP_FFT_SIZE) ||
        (sample_rate_hz == 0U) ||
        (scale_v_per_code <= 0.0f))
    {
        return false;
    }

    if (!Preprocess_AdcToCenteredVolts(
            samples,
            sample_count,
            scale_v_per_code,
            s_centered_input,
            &preprocess_result))
    {
        return false;
    }

    /*
     * 保留一份未加窗数据用于正弦拟合。
     */
    memcpy(
        s_fft_input,
        s_centered_input,
        sizeof(s_fft_input));

    if (!Window_ApplyInPlace(
            s_fft_input,
            s_hann_window,
            APP_FFT_SIZE))
    {
        return false;
    }

    arm_rfft_fast_f32(
        &s_rfft_instance,
        s_fft_input,
        s_fft_output,
        0U);

    if (!FFTAnalyzer_BuildSpectrum(
            s_window_info.coherent_gain))
    {
        return false;
    }

    search_start_bin =
        APP_FFT_SEARCH_START_BIN;

    if (search_start_bin < 1U)
    {
        search_start_bin = 1U;
    }

    search_end_bin =
        FFT_ANALYZER_HALF_SIZE - 1U;

    if (search_start_bin >
        search_end_bin)
    {
        return false;
    }

    peak_bin = search_start_bin;

    peak_amplitude =
        s_amplitude_spectrum[peak_bin];

    for (k = search_start_bin + 1U;
         k <= search_end_bin;
         ++k)
    {
        if (s_amplitude_spectrum[k] >
            peak_amplitude)
        {
            peak_amplitude =
                s_amplitude_spectrum[k];

            peak_bin = k;
        }
    }

    FFTAnalyzer_InterpolatePeak(
        peak_bin,
        &peak_bin_offset,
        &interpolated_amplitude);

    bin_width_hz =
        (float32_t)sample_rate_hz /
        (float32_t)APP_FFT_SIZE;

    initial_frequency_hz =
        ((float32_t)peak_bin +
         peak_bin_offset) *
        bin_width_hz;

    refined_frequency_hz =
        initial_frequency_hz;

    refined_amplitude_volts =
        interpolated_amplitude;

    if ((peak_bin > search_start_bin) &&
        (peak_bin < search_end_bin))
    {
        /*
         * FFT负责粗定位，最小二乘拟合负责
         * 非整频点的频率和幅值精修。
         */
        (void)FFTAnalyzer_RefinePeak(
            s_centered_input,
            sample_count,
            (float32_t)sample_rate_hz,
            bin_width_hz,
            initial_frequency_hz,
            &refined_frequency_hz,
            &refined_amplitude_volts);
    }

    result->fft_size =
        APP_FFT_SIZE;

    result->sample_rate_hz =
        (float32_t)sample_rate_hz;

    result->bin_width_hz =
        bin_width_hz;

    result->peak_bin =
        peak_bin;

    result->peak_bin_position =
        refined_frequency_hz /
        bin_width_hz;

    result->peak_frequency_hz =
        refined_frequency_hz;

    result->peak_amplitude_volts =
        refined_amplitude_volts;

    result->peak_rms_volts =
        refined_amplitude_volts *
        FFT_ANALYZER_ONE_OVER_SQRT_TWO;

    result->dc_volts =
        preprocess_result.dc_volts;

    result->window_coherent_gain =
        s_window_info.coherent_gain;

    result->signal_too_small =
        (refined_amplitude_volts <
         APP_FFT_MIN_PEAK_AMPLITUDE_V);

    result->peak_at_boundary =
        ((peak_bin == search_start_bin) ||
         (peak_bin == search_end_bin));

    result->valid =
        (!result->signal_too_small) &&
        (!result->peak_at_boundary);

    return result->valid;
}

const float32_t *
FFTAnalyzer_GetAmplitudeSpectrum(void)
{
    return s_amplitude_spectrum;
}

uint32_t
FFTAnalyzer_GetSpectrumBinCount(void)
{
    return APP_FFT_SPECTRUM_BINS;
}
