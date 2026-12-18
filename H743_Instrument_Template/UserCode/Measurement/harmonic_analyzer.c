#include "harmonic_analyzer.h"

#include "preprocess.h"
#include "window.h"
#include "single_dft.h"

#include <stddef.h>
#include <string.h>

static float32_t
    s_harmonic_centered_samples[
        APP_FFT_SIZE];

static float32_t
    s_harmonic_hann_window[
        APP_FFT_SIZE];

static WindowInfo
    s_harmonic_window_info;

static bool
    s_harmonic_initialized = false;

bool HarmonicAnalyzer_Init(void)
{
    s_harmonic_initialized = false;

    memset(
        s_harmonic_centered_samples,
        0,
        sizeof(s_harmonic_centered_samples));

    memset(
        s_harmonic_hann_window,
        0,
        sizeof(s_harmonic_hann_window));

    if (APP_HARMONIC_MAX_ORDER < 2U)
    {
        return false;
    }

    if (APP_FFT_SIZE !=
        APP_ADC_BLOCK_SAMPLES)
    {
        return false;
    }

    if (!Window_GenerateHann(
            s_harmonic_hann_window,
            APP_FFT_SIZE,
            &s_harmonic_window_info))
    {
        return false;
    }

    s_harmonic_initialized = true;

    return true;
}

bool HarmonicAnalyzer_Calculate(
    const uint16_t *samples,
    uint32_t sample_count,
    uint32_t sample_rate_hz,
    float32_t scale_v_per_code,
    float32_t fundamental_frequency_hz,
    HarmonicAnalyzerResult *result)
{
    uint32_t order;

    float32_t nyquist_frequency_hz;
    float32_t fundamental_rms_volts;

    PreprocessResult preprocess_result;

    if (result == NULL)
    {
        return false;
    }

    memset(
        result,
        0,
        sizeof(*result));

    result->requested_max_order =
        APP_HARMONIC_MAX_ORDER;

    result->sample_rate_hz =
        (float32_t)sample_rate_hz;

    result->fundamental_frequency_hz =
        fundamental_frequency_hz;

    if ((!s_harmonic_initialized) ||
        (samples == NULL) ||
        (sample_count != APP_FFT_SIZE) ||
        (sample_rate_hz == 0U) ||
        (scale_v_per_code <= 0.0f))
    {
        result->calculation_failed = true;
        return false;
    }

    nyquist_frequency_hz =
        (float32_t)sample_rate_hz *
        0.5f;

    if ((fundamental_frequency_hz <= 0.0f) ||
        (fundamental_frequency_hz >=
         nyquist_frequency_hz))
    {
        result->frequency_invalid = true;
        return false;
    }

    if (!Preprocess_AdcToCenteredVolts(
            samples,
            sample_count,
            scale_v_per_code,
            s_harmonic_centered_samples,
            &preprocess_result))
    {
        result->calculation_failed = true;
        return false;
    }

    result->dc_volts =
        preprocess_result.dc_volts;

    for (order = 1U;
         order <= APP_HARMONIC_MAX_ORDER;
         ++order)
    {
        float32_t harmonic_frequency_hz;

        SingleDFTResult tone_result;

        harmonic_frequency_hz =
            fundamental_frequency_hz *
            (float32_t)order;

        /*
         * Nyquist频点本身不作为普通正弦频点分析。
         */
        if (harmonic_frequency_hz >=
            nyquist_frequency_hz)
        {
            result->nyquist_limited = true;
            break;
        }

        if (!SingleDFT_Calculate(
                s_harmonic_centered_samples,
                s_harmonic_hann_window,
                sample_count,
                (float32_t)sample_rate_hz,
                harmonic_frequency_hz,
                s_harmonic_window_info.coherent_gain,
                &tone_result))
        {
            result->calculation_failed = true;
            return false;
        }

        result->harmonic_peak_volts[order] =
            tone_result.amplitude_peak_volts;

        result->harmonic_rms_volts[order] =
            tone_result.amplitude_rms_volts;

        result->harmonic_phase_radians[order] =
            tone_result.phase_radians;

        result->analyzed_max_order =
            order;
    }

    if (result->analyzed_max_order < 2U)
    {
        result->nyquist_limited = true;
        return false;
    }

    fundamental_rms_volts =
        result->harmonic_rms_volts[1U];

    if (fundamental_rms_volts <
        APP_HARMONIC_MIN_FUNDAMENTAL_RMS_V)
    {
        result->fundamental_too_small = true;
        return false;
    }

    result->harmonic_percent[1U] =
        100.0f;

    for (order = 2U;
         order <= result->analyzed_max_order;
         ++order)
    {
        result->harmonic_percent[order] =
            result->harmonic_rms_volts[order] /
            fundamental_rms_volts *
            100.0f;
    }

    result->valid = true;

    return true;
}
