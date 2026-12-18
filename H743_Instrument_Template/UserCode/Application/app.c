#include "app.h"

#include "app_config.h"
#include "board_config.h"

#include "bsp_time.h"
#include "bsp_adc_pair.h"
#include "bsp_debug_uart.h"

#include "instrument_types.h"
#include "time_domain.h"
#include "frequency.h"
#include "low_frequency.h"
#include "cycle_sync.h"
#include "phase_gain.h"
#include "dac_generator.h"
#include "fft_analyzer.h"
#include "harmonic_analyzer.h"
#include "thd.h"
#include "waveform_features.h"
#include "waveform_classifier.h"
#include "waveform_tracker.h"
#include "fll.h"
#include "digital_pll.h"
#include "goertzel.h"
#include "power_basic.h"
#include "sweep.h"

#include <stdint.h>
#include <string.h>

/* =========================================================
 * Application runtime state
 * ========================================================= */

static AdcPairBlock s_adc_block;

static TimeDomainResult s_adc1_time;
static TimeDomainResult s_adc2_time;

static FrequencyResult s_adc1_frequency;
static FrequencyResult s_adc2_frequency;

static FLLState s_adc1_fll_state;
static FLLResult s_adc1_fll_result;

static DigitalPLLState s_adc1_pll_state;
static DigitalPLLResult s_adc1_pll_result;

static GoertzelResult s_adc1_goertzel_1;
static GoertzelResult s_adc1_goertzel_2;

static LowFrequencyEstimator s_adc1_low_frequency;
static LowFrequencyEstimator s_adc2_low_frequency;

static CycleSyncResult s_adc1_cycle;
static CycleSyncResult s_adc2_cycle;
static PhaseGainResult s_phase_gain;
static PowerBasicResult s_power_basic_result;
static SweepContext s_sweep;

/*
 * First sweep verification table.
 *
 * PA4 is connected to both PC4 and PB1,
 * so every point should have gain about 1
 * and phase about 0 degrees.
 */
static const float32_t
    s_sweep_frequency_table_hz[] =
{
    500.0f,
    1000.0f,
    2000.0f,
    3000.0f,
    5000.0f
};

static FFTAnalyzerResult s_adc1_fft;
static HarmonicAnalyzerResult s_adc1_harmonics;
static THDResult s_adc1_thd;
static WaveformFeaturesResult s_adc1_waveform_features;
static WaveformClassifierResult s_adc1_waveform_classification;
static WaveformTracker s_adc1_waveform_tracker;
static WaveformTrackerResult s_adc1_waveform_tracking;

static uint32_t s_fft_block_counter = 0U;

static uint32_t s_report_last_us = 0U;
static uint32_t s_report_page = 0U;

static uint32_t s_sequence = 0U;

static uint32_t s_buffer_half = 0U;
static uint32_t s_process_us = 0U;
static uint32_t s_max_process_us = 0U;

/* =========================================================
 * Internal helpers
 * ========================================================= */

static uint32_t App_VoltsToMillivolts(float volts)
{
    if (volts <= 0.0f)
    {
        return 0U;
    }

    return (uint32_t)(volts * 1000.0f + 0.5f);
}

static const FrequencyResult *App_SelectFrequency(
    const FrequencyResult *high_frequency,
    const LowFrequencyEstimator *low_estimator,
    char *source)
{
    const FrequencyResult *low_frequency;

    float difference;
    float allowed_difference;

    if ((high_frequency == 0) ||
        (low_estimator == 0) ||
        (source == 0))
    {
        return high_frequency;
    }

    /*
     * 默认使用高速单块结果。
     */
    *source = 'H';

    /*
     * 低频测量器尚未得到有效结果。
     */
    if (!LowFrequency_HasResult(low_estimator))
    {
        return high_frequency;
    }

    low_frequency =
        LowFrequency_GetResult(low_estimator);

    if (low_frequency == 0)
    {
        return high_frequency;
    }

    /*
     * 高速结果有效时：
     *
     * 默认继续使用高速结果。
     *
     * 只有满足以下全部条件才切换到低频结果：
     *
     * 1. 高速结果不超过300 Hz；
     * 2. 低频结果有效；
     * 3. 低频结果不超过300 Hz；
     * 4. 两种算法测得的频率基本一致。
     */
    if (high_frequency->valid)
    {
        if ((high_frequency->frequency_hz <=
             APP_LOW_FREQ_SELECT_MAX_HZ) &&
            low_frequency->valid &&
            (low_frequency->frequency_hz <=
             APP_LOW_FREQ_SELECT_MAX_HZ))
        {
            difference =
                high_frequency->frequency_hz -
                low_frequency->frequency_hz;

            if (difference < 0.0f)
            {
                difference = -difference;
            }

            /*
             * 允许两种算法相差10%。
             *
             * 对极低频信号，最低允许差值为1 Hz。
             */
            allowed_difference =
                high_frequency->frequency_hz *
                0.10f;

            if (allowed_difference < 1.0f)
            {
                allowed_difference = 1.0f;
            }

            if (difference <= allowed_difference)
            {
                *source = 'L';
                return low_frequency;
            }
        }

        return high_frequency;
    }

    /*
     * 高速结果无效时：
     *
     * 只有高速算法明确表示“交点数量不足”，
     * 才允许退回低频长窗口结果。
     *
     * SMALL=1或UNST=1时不能使用旧低频结果，
     * 否则拔掉信号或波形异常后可能继续显示旧频率。
     */
    if (high_frequency->too_few_crossings &&
        low_frequency->valid &&
        (low_frequency->frequency_hz <=
         APP_LOW_FREQ_SELECT_MAX_HZ))
    {
        *source = 'L';
        return low_frequency;
    }

    return high_frequency;
}

static void App_ProcessAdcBlock(const AdcPairBlock *block)
{
    uint32_t start_us;
    uint32_t elapsed_us;

    if (block == 0)
    {
        return;
    }

    start_us = BSP_Time_GetUs();

    s_sequence = block->sequence;
    s_buffer_half = block->buffer_half;

    if (!block->overwritten)
    {
        if (TimeDomain_Calculate(
                block->adc1_data,
                block->sample_count,
                BOARD_ADC1_SCALE_V_PER_CODE,
                &s_adc1_time))
        {
            (void)Frequency_Calculate(
                block->adc1_data,
                block->sample_count,
                block->sample_rate_hz,
                &s_adc1_time,
                &s_adc1_frequency);

            /*
             * 第一版FLL使用ADC1高速单块测频结果。
             *
             * 频率低于300Hz、结果无效或质量太低时，
             * FLL内部会把本次更新视为无效测量。
             */
            (void)FLL_Update(
                &s_adc1_fll_state,
                s_adc1_frequency.valid,
                s_adc1_frequency.frequency_hz,
                s_adc1_frequency.quality,
                block->timestamp_us,
                &s_adc1_fll_result);

            (void)DigitalPLL_ProcessBlock(
                &s_adc1_pll_state,
                block->adc1_data,
                block->sample_count,
                block->sample_rate_hz,
                BOARD_ADC1_SCALE_V_PER_CODE,
                s_adc1_fll_result.valid &&
                    s_adc1_fll_result.measurement_valid,
                s_adc1_fll_result.tracked_frequency_hz,
                &s_adc1_pll_result);

            (void)CycleSync_Calculate(
                block->adc1_data,
                block->sample_count,
                block->sample_rate_hz,
                &s_adc1_time,
                &s_adc1_cycle);
        }

        if (TimeDomain_Calculate(
                block->adc2_data,
                block->sample_count,
                BOARD_ADC2_SCALE_V_PER_CODE,
                &s_adc2_time))
        {
            (void)Frequency_Calculate(
                block->adc2_data,
                block->sample_count,
                block->sample_rate_hz,
                &s_adc2_time,
                &s_adc2_frequency);

            (void)CycleSync_Calculate(
                block->adc2_data,
                block->sample_count,
                block->sample_rate_hz,
                &s_adc2_time,
                &s_adc2_cycle);
        }

        /*
         * ADC1作为电压通道，
         * ADC2作为电流通道。
         */
        (void)PowerBasic_Calculate(
            block->adc1_data,
            block->adc2_data,
            block->sample_count,
            BOARD_ADC1_SCALE_V_PER_CODE,
            BOARD_ADC2_SCALE_V_PER_CODE,
            APP_POWER_VOLTAGE_ADC_ZERO_V,
            APP_POWER_CURRENT_ADC_ZERO_V,
            APP_POWER_VOLTAGE_GAIN_V_PER_ADC_V,
            APP_POWER_CURRENT_GAIN_A_PER_ADC_V,
            &s_power_basic_result);

        /*
         * 必须等当前数据块的ADC1和ADC2都计算完成后，
         * 再计算双通道增益和相位。
         */
        (void)PhaseGain_Calculate(
            &s_adc1_time,
            &s_adc2_time,
            &s_adc1_cycle,
            &s_adc2_cycle,
            block->sample_rate_hz,
            &s_phase_gain);

        /*
         * 第一版只对ADC1运行FFT。
         *
         * 每APP_FFT_BLOCK_DIVIDER个数据块
         * 执行一次，避免无意义地重复计算。
         */
        s_fft_block_counter++;

        if (s_fft_block_counter >=
            APP_FFT_BLOCK_DIVIDER)
        {
            s_fft_block_counter = 0U;

            /*
             * Two fixed-frequency Goertzel detectors.
             *
             * They are calculated at the same rate as
             * FFT, once every APP_FFT_BLOCK_DIVIDER
             * ADC blocks.
             */
            (void)Goertzel_Calculate(
                block->adc1_data,
                block->sample_count,
                block->sample_rate_hz,
                BOARD_ADC1_SCALE_V_PER_CODE,
                APP_GOERTZEL_TARGET_1_HZ,
                &s_adc1_goertzel_1);

            (void)Goertzel_Calculate(
                block->adc1_data,
                block->sample_count,
                block->sample_rate_hz,
                BOARD_ADC1_SCALE_V_PER_CODE,
                APP_GOERTZEL_TARGET_2_HZ,
                &s_adc1_goertzel_2);

            /*
             * 清除本次分析结果。
             *
             * 注意：只能清除结果，不能清除
             * s_adc1_waveform_tracker，
             * 因为它需要保存跨数据块历史。
             */
            memset(
                &s_adc1_harmonics,
                0,
                sizeof(s_adc1_harmonics));

            memset(
                &s_adc1_thd,
                0,
                sizeof(s_adc1_thd));

            memset(
                &s_adc1_waveform_features,
                0,
                sizeof(s_adc1_waveform_features));

            memset(
                &s_adc1_waveform_classification,
                0,
                sizeof(
                    s_adc1_waveform_classification));

            if (FFTAnalyzer_Calculate(
                    block->adc1_data,
                    block->sample_count,
                    block->sample_rate_hz,
                    BOARD_ADC1_SCALE_V_PER_CODE,
                    &s_adc1_fft))
            {
                if (HarmonicAnalyzer_Calculate(
                        block->adc1_data,
                        block->sample_count,
                        block->sample_rate_hz,
                        BOARD_ADC1_SCALE_V_PER_CODE,
                        s_adc1_fft.peak_frequency_hz,
                        &s_adc1_harmonics))
                {
                    if (THD_Calculate(
                            &s_adc1_harmonics,
                            &s_adc1_thd))
                    {
                        if (WaveformFeatures_Calculate(
                                &s_adc1_time,
                                &s_adc1_cycle,
                                &s_adc1_harmonics,
                                &s_adc1_thd,
                                BOARD_ADC1_SCALE_V_PER_CODE,
                                &s_adc1_waveform_features))
                        {
                            (void)
                                WaveformClassifier_Calculate(
                                    &s_adc1_waveform_features,
                                    &s_adc1_waveform_classification);
                        }
                    }
                }
            }

            /*
             * 无论本次分类是否成功，都更新跟踪器。
             *
             * 分类无效时，跟踪器会把本次结果
             * 当作UNKNOWN票。
             */
            (void)WaveformTracker_Update(
                &s_adc1_waveform_tracker,
                &s_adc1_waveform_classification,
                &s_adc1_waveform_tracking);
        }

        (void)LowFrequency_PushBlock(
            &s_adc1_low_frequency,
            block->adc1_data,
            block->sample_count);

        (void)LowFrequency_PushBlock(
            &s_adc2_low_frequency,
            block->adc2_data,
            block->sample_count);
    }

    elapsed_us = BSP_Time_ElapsedUs(start_us);
    s_process_us = elapsed_us;

    if (elapsed_us > s_max_process_us)
    {
        s_max_process_us = elapsed_us;
    }
}
static void App_PrintFFT(
    const FFTAnalyzerResult *result)
{
    uint32_t frequency_millihz;
    uint32_t bin_thousandths;

    uint32_t peak_mv;
    uint32_t rms_mv;
    uint32_t dc_mv;

    if (result == 0)
    {
        return;
    }

    if (!result->valid)
    {
        BSP_DebugUART_Printf(
            "FFT1 INVALID SMALL=%u EDGE=%u\r\n",
            result->signal_too_small ? 1U : 0U,
            result->peak_at_boundary ? 1U : 0U);

        return;
    }

    frequency_millihz =
        (uint32_t)(
            result->peak_frequency_hz *
            1000.0f +
            0.5f);

    bin_thousandths =
        (uint32_t)(
            result->peak_bin_position *
            1000.0f +
            0.5f);

    peak_mv =
        App_VoltsToMillivolts(
            result->peak_amplitude_volts);

    rms_mv =
        App_VoltsToMillivolts(
            result->peak_rms_volts);

    dc_mv =
        App_VoltsToMillivolts(
            result->dc_volts);

    BSP_DebugUART_Printf(
        "FFT1 F=%lu.%03luHz "
        "B=%lu.%03lu "
        "VP=%lumV RMS=%lumV DC=%lumV\r\n",
        (unsigned long)(
            frequency_millihz / 1000UL),
        (unsigned long)(
            frequency_millihz % 1000UL),
        (unsigned long)(
            bin_thousandths / 1000UL),
        (unsigned long)(
            bin_thousandths % 1000UL),
        (unsigned long)peak_mv,
        (unsigned long)rms_mv,
        (unsigned long)dc_mv);
}

static uint32_t App_PercentToHundredths(
    float value)
{
    if (value <= 0.0f)
    {
        return 0U;
    }

    return (uint32_t)(
        value * 100.0f +
        0.5f);
}

static void App_PrintHarmonics(
    const HarmonicAnalyzerResult *harmonics,
    const THDResult *thd)
{
    uint32_t h2;
    uint32_t h3;
    uint32_t h4;
    uint32_t h5;

    uint32_t h6;
    uint32_t h7;
    uint32_t h8;
    uint32_t h9;
    uint32_t h10;

    uint32_t thd_hundredths;
    uint32_t fundamental_mv;

    if ((harmonics == 0) ||
        (thd == 0))
    {
        return;
    }

    if ((!harmonics->valid) ||
        (!thd->valid))
    {
        BSP_DebugUART_Printf(
            "HAR1 INVALID FREQ=%u SMALL=%u "
            "NYQ=%u FAIL=%u\r\n",
            harmonics->frequency_invalid ?
                1U : 0U,
            harmonics->fundamental_too_small ?
                1U : 0U,
            harmonics->nyquist_limited ?
                1U : 0U,
            harmonics->calculation_failed ?
                1U : 0U);

        return;
    }

    fundamental_mv =
        App_VoltsToMillivolts(
            harmonics->
                harmonic_peak_volts[1U]);

    h2 = App_PercentToHundredths(
        harmonics->harmonic_percent[2U]);

    h3 = App_PercentToHundredths(
        harmonics->harmonic_percent[3U]);

    h4 = App_PercentToHundredths(
        harmonics->harmonic_percent[4U]);

    h5 = App_PercentToHundredths(
        harmonics->harmonic_percent[5U]);

    h6 = App_PercentToHundredths(
        harmonics->harmonic_percent[6U]);

    h7 = App_PercentToHundredths(
        harmonics->harmonic_percent[7U]);

    h8 = App_PercentToHundredths(
        harmonics->harmonic_percent[8U]);

    h9 = App_PercentToHundredths(
        harmonics->harmonic_percent[9U]);

    h10 = App_PercentToHundredths(
        harmonics->harmonic_percent[10U]);

    thd_hundredths =
        App_PercentToHundredths(
            thd->thd_percent);

    BSP_DebugUART_Printf(
        "HAR1 V1=%lumV "
        "H2=%lu.%02lu%% "
        "H3=%lu.%02lu%% "
        "H4=%lu.%02lu%% "
        "H5=%lu.%02lu%%\r\n",
        (unsigned long)fundamental_mv,
        (unsigned long)(h2 / 100UL),
        (unsigned long)(h2 % 100UL),
        (unsigned long)(h3 / 100UL),
        (unsigned long)(h3 % 100UL),
        (unsigned long)(h4 / 100UL),
        (unsigned long)(h4 % 100UL),
        (unsigned long)(h5 / 100UL),
        (unsigned long)(h5 % 100UL));

    BSP_DebugUART_Printf(
        "HAR1 H6=%lu.%02lu%% "
        "H7=%lu.%02lu%% "
        "H8=%lu.%02lu%% "
        "H9=%lu.%02lu%% "
        "H10=%lu.%02lu%% "
        "THD%lu=%lu.%02lu%%\r\n",
        (unsigned long)(h6 / 100UL),
        (unsigned long)(h6 % 100UL),
        (unsigned long)(h7 / 100UL),
        (unsigned long)(h7 % 100UL),
        (unsigned long)(h8 / 100UL),
        (unsigned long)(h8 % 100UL),
        (unsigned long)(h9 / 100UL),
        (unsigned long)(h9 % 100UL),
        (unsigned long)(h10 / 100UL),
        (unsigned long)(h10 % 100UL),
        (unsigned long)thd->max_order_used,
        (unsigned long)(
            thd_hundredths / 100UL),
        (unsigned long)(
            thd_hundredths % 100UL));
}

static uint32_t App_RatioToThousandths(
    float value)
{
    if (value <= 0.0f)
    {
        return 0U;
    }

    return (uint32_t)(
        value * 1000.0f +
        0.5f);
}

static void App_PrintWaveformFeatures(
    const WaveformFeaturesResult *features)
{
    uint32_t crest_thousandths;

    uint32_t symmetry_hundredths;
    uint32_t duty_tenths;
    uint32_t fundamental_share_hundredths;

    uint32_t even_hundredths;
    uint32_t odd_hundredths;

    uint32_t h2_hundredths;
    uint32_t h3_hundredths;
    uint32_t h5_hundredths;

    uint32_t dominant_hundredths;
    uint32_t thd_hundredths;

    if (features == 0)
    {
        return;
    }

    if (!features->valid)
    {
        BSP_DebugUART_Printf(
            "WF1 INVALID IN=%u T=%u C=%u "
            "HAR=%u THD=%u SMALL=%u\r\n",
            features->input_invalid ?
                1U : 0U,
            features->time_invalid ?
                1U : 0U,
            features->cycle_invalid ?
                1U : 0U,
            features->harmonic_invalid ?
                1U : 0U,
            features->thd_invalid ?
                1U : 0U,
            features->signal_too_small ?
                1U : 0U);

        return;
    }

    crest_thousandths =
        App_RatioToThousandths(
            features->crest_factor);

    symmetry_hundredths =
        App_PercentToHundredths(
            features->peak_symmetry_percent);

    duty_tenths =
        (uint32_t)(
            features->duty_cycle_percent *
            10.0f +
            0.5f);

    fundamental_share_hundredths =
        App_PercentToHundredths(
            features->
                fundamental_rms_share_percent);

    even_hundredths =
        App_PercentToHundredths(
            features->
                even_harmonic_rss_percent);

    odd_hundredths =
        App_PercentToHundredths(
            features->
                odd_harmonic_rss_percent);

    h2_hundredths =
        App_PercentToHundredths(
            features->h2_percent);

    h3_hundredths =
        App_PercentToHundredths(
            features->h3_percent);

    h5_hundredths =
        App_PercentToHundredths(
            features->h5_percent);

    dominant_hundredths =
        App_PercentToHundredths(
            features->
                dominant_harmonic_percent);

    thd_hundredths =
        App_PercentToHundredths(
            features->thd_percent);

    BSP_DebugUART_Printf(
        "WF1 CF=%lu.%03lu "
        "SYM=%lu.%02lu%% "
        "D=%lu.%lu%% "
        "F1R=%lu.%02lu%%\r\n",
        (unsigned long)(
            crest_thousandths / 1000UL),
        (unsigned long)(
            crest_thousandths % 1000UL),
        (unsigned long)(
            symmetry_hundredths / 100UL),
        (unsigned long)(
            symmetry_hundredths % 100UL),
        (unsigned long)(
            duty_tenths / 10UL),
        (unsigned long)(
            duty_tenths % 10UL),
        (unsigned long)(
            fundamental_share_hundredths /
            100UL),
        (unsigned long)(
            fundamental_share_hundredths %
            100UL));

    BSP_DebugUART_Printf(
        "WF1 EV=%lu.%02lu%% "
        "OD=%lu.%02lu%% "
        "H2=%lu.%02lu%% "
        "H3=%lu.%02lu%% "
        "H5=%lu.%02lu%% "
        "DOM=H%lu/%lu.%02lu%% "
        "THD=%lu.%02lu%%\r\n",
        (unsigned long)(
            even_hundredths / 100UL),
        (unsigned long)(
            even_hundredths % 100UL),
        (unsigned long)(
            odd_hundredths / 100UL),
        (unsigned long)(
            odd_hundredths % 100UL),
        (unsigned long)(
            h2_hundredths / 100UL),
        (unsigned long)(
            h2_hundredths % 100UL),
        (unsigned long)(
            h3_hundredths / 100UL),
        (unsigned long)(
            h3_hundredths % 100UL),
        (unsigned long)(
            h5_hundredths / 100UL),
        (unsigned long)(
            h5_hundredths % 100UL),
        (unsigned long)
            features->
                dominant_harmonic_order,
        (unsigned long)(
            dominant_hundredths / 100UL),
        (unsigned long)(
            dominant_hundredths % 100UL),
        (unsigned long)(
            thd_hundredths / 100UL),
        (unsigned long)(
            thd_hundredths % 100UL));
}

static uint32_t App_UnitScoreToTenthsPercent(
    float value)
{
    if (value <= 0.0f)
    {
        return 0U;
    }

    if (value >= 1.0f)
    {
        return 1000U;
    }

    /*
     * 0～1转换为0.0～100.0%。
     */
    return (uint32_t)(
        value * 1000.0f +
        0.5f);
}

static void App_PrintWaveformClassification(
    const WaveformClassifierResult *classification)
{
    uint32_t confidence_tenths;
    uint32_t sine_tenths;
    uint32_t triangle_tenths;
    uint32_t square_tenths;
    uint32_t pulse_tenths;

    if (classification == 0)
    {
        return;
    }

    if (!classification->valid)
    {
        BSP_DebugUART_Printf(
            "WFC1 INVALID IN=%u HARM=%u\r\n",
            classification->input_invalid ?
                1U : 0U,
            classification->
                insufficient_harmonics ?
                1U : 0U);

        return;
    }

    confidence_tenths =
        App_UnitScoreToTenthsPercent(
            classification->confidence);

    sine_tenths =
        App_UnitScoreToTenthsPercent(
            classification->sine_score);

    triangle_tenths =
        App_UnitScoreToTenthsPercent(
            classification->triangle_score);

    square_tenths =
        App_UnitScoreToTenthsPercent(
            classification->square_score);

    pulse_tenths =
        App_UnitScoreToTenthsPercent(
            classification->pulse_score);

    BSP_DebugUART_Printf(
        "WFC1 TYPE=%s CONF=%lu.%lu%% "
        "AMB=%u "
        "S=%lu.%lu%% T=%lu.%lu%% "
        "Q=%lu.%lu%% P=%lu.%lu%%\r\n",
        WaveformClassifier_GetTypeName(
            classification->type),
        (unsigned long)(
            confidence_tenths / 10UL),
        (unsigned long)(
            confidence_tenths % 10UL),
        classification->ambiguous ?
            1U : 0U,
        (unsigned long)(
            sine_tenths / 10UL),
        (unsigned long)(
            sine_tenths % 10UL),
        (unsigned long)(
            triangle_tenths / 10UL),
        (unsigned long)(
            triangle_tenths % 10UL),
        (unsigned long)(
            square_tenths / 10UL),
        (unsigned long)(
            square_tenths % 10UL),
        (unsigned long)(
            pulse_tenths / 10UL),
        (unsigned long)(
            pulse_tenths % 10UL));
}

static void App_PrintWaveformTracking(
    const WaveformTrackerResult *tracking)
{
    uint32_t stable_confidence_tenths;
    uint32_t candidate_confidence_tenths;

    if (tracking == 0)
    {
        return;
    }

    if (!tracking->valid)
    {
        BSP_DebugUART_SendString(
            "WTR1 INVALID\r\n");

        return;
    }

    if (!tracking->ready)
    {
        BSP_DebugUART_Printf(
            "WTR1 WAIT N=%lu/%lu\r\n",
            (unsigned long)
                tracking->window_count,
            (unsigned long)
                APP_WAVEFORM_TRACKER_WINDOW_SIZE);

        return;
    }

    stable_confidence_tenths =
        App_UnitScoreToTenthsPercent(
            tracking->stable_confidence);

    candidate_confidence_tenths =
        App_UnitScoreToTenthsPercent(
            tracking->candidate_confidence);

    BSP_DebugUART_Printf(
        "WTR1 STABLE=%s CONF=%lu.%lu%% "
        "SV=%lu/%lu "
        "CAND=%s CV=%lu/%lu.%lu%% "
        "UNK=%lu\r\n",
        WaveformClassifier_GetTypeName(
            tracking->stable_type),
        (unsigned long)(
            stable_confidence_tenths / 10UL),
        (unsigned long)(
            stable_confidence_tenths % 10UL),
        (unsigned long)
            tracking->stable_votes,
        (unsigned long)
            tracking->window_count,
        WaveformClassifier_GetTypeName(
            tracking->candidate_type),
        (unsigned long)
            tracking->candidate_votes,
        (unsigned long)(
            candidate_confidence_tenths / 10UL),
        (unsigned long)(
            candidate_confidence_tenths % 10UL),
        (unsigned long)
            tracking->unknown_votes);
}

static void App_PrintOneFrequency(
    const char *name,
    char source,
    const FrequencyResult *result)
{
    uint32_t frequency_millihz;
    uint32_t quality_percent;

    if ((name == 0) || (result == 0))
    {
        return;
    }

    if (!result->valid)
    {
        BSP_DebugUART_Printf(
            "%s[%c] INVALID X=%lu P=%lu SMALL=%u FEW=%u UNST=%u\r\n",
            name,
            source,
            (unsigned long)result->crossing_count,
            (unsigned long)result->period_count,
            result->signal_too_small ? 1U : 0U,
            result->too_few_crossings ? 1U : 0U,
            result->unstable ? 1U : 0U);

        return;
    }

    frequency_millihz =
        (uint32_t)(result->frequency_hz * 1000.0f + 0.5f);

    quality_percent =
        (uint32_t)(result->quality * 100.0f + 0.5f);

    BSP_DebugUART_Printf(
        "%s[%c]=%lu.%03luHz X=%lu P=%lu Q=%lu%%\r\n",
        name,
        source,
        (unsigned long)(frequency_millihz / 1000UL),
        (unsigned long)(frequency_millihz % 1000UL),
        (unsigned long)result->crossing_count,
        (unsigned long)result->period_count,
        (unsigned long)quality_percent);
}

static void App_PrintOneCycle(
    const char *name,
    const CycleSyncResult *result)
{
    uint32_t duty_tenths;

    uint32_t high_time_ns;
    uint32_t low_time_ns;

    uint32_t quality_percent;

    if ((name == 0) || (result == 0))
    {
        return;
    }

    if (!result->valid)
    {
        BSP_DebugUART_Printf(
            "%s[H] INVALID R=%lu F=%lu N=%lu "
            "SMALL=%u FEW=%u UNST=%u\r\n",
            name,
            (unsigned long)result->rising_edge_count,
            (unsigned long)result->falling_edge_count,
            (unsigned long)result->complete_cycle_count,
            result->signal_too_small ? 1U : 0U,
            result->too_few_edges ? 1U : 0U,
            result->unstable ? 1U : 0U);

        return;
    }

    duty_tenths =
        (uint32_t)(
            result->duty_cycle_percent *
            10.0f +
            0.5f);

    /*
     * 内部转换成ns，再以xxx.xxx us形式输出，
     * 避免printf使用浮点格式。
     */
    high_time_ns =
        (uint32_t)(
            result->high_time_us *
            1000.0f +
            0.5f);

    low_time_ns =
        (uint32_t)(
            result->low_time_us *
            1000.0f +
            0.5f);

    quality_percent =
        (uint32_t)(
            result->quality *
            100.0f +
            0.5f);

    BSP_DebugUART_Printf(
        "%s[H] D=%lu.%lu%% "
        "TH=%lu.%03luus TL=%lu.%03luus "
        "N=%lu Q=%lu%%\r\n",
        name,
        (unsigned long)(duty_tenths / 10UL),
        (unsigned long)(duty_tenths % 10UL),
        (unsigned long)(high_time_ns / 1000UL),
        (unsigned long)(high_time_ns % 1000UL),
        (unsigned long)(low_time_ns / 1000UL),
        (unsigned long)(low_time_ns % 1000UL),
        (unsigned long)result->complete_cycle_count,
        (unsigned long)quality_percent);
}

static uint32_t App_AbsInt32(int32_t value)
{
    if (value < 0)
    {
        return (uint32_t)(-value);
    }

    return (uint32_t)value;
}

static int32_t App_FloatToSignedMilli(
    float value)
{
    return (int32_t)(
        value * 1000.0f +
        ((value >= 0.0f) ?
         0.5f : -0.5f));
}

static int32_t App_FloatToSignedTenths(
    float value)
{
    return (int32_t)(
        value * 10.0f +
        ((value >= 0.0f) ?
         0.5f : -0.5f));
}

static void App_PrintFLL(
    const FLLResult *result)
{
    uint32_t frequency_millihz;
    uint32_t quality_percent;

    int32_t error_millihz;
    int32_t rate_tenths;

    uint32_t error_absolute;
    uint32_t rate_absolute;

    char error_sign;
    char rate_sign;

    if (result == 0)
    {
        return;
    }

    if (!result->valid)
    {
        BSP_DebugUART_Printf(
            "FLL1[H] INVALID INIT=%u "
            "LOCK=%u MISS=%lu\r\n",
            result->initialized ?
                1U : 0U,
            result->locked ?
                1U : 0U,
            (unsigned long)
                result->invalid_count);

        return;
    }

    frequency_millihz =
        (uint32_t)(
            result->tracked_frequency_hz *
            1000.0f +
            0.5f);

    error_millihz =
        App_FloatToSignedMilli(
            result->tracking_error_hz);

    rate_tenths =
        App_FloatToSignedTenths(
            result->
                frequency_rate_hz_per_s);

    error_sign =
        (error_millihz < 0) ?
        '-' : '+';

    rate_sign =
        (rate_tenths < 0) ?
        '-' : '+';

    error_absolute =
        App_AbsInt32(
            error_millihz);

    rate_absolute =
        App_AbsInt32(
            rate_tenths);

    quality_percent =
        (uint32_t)(
            result->quality *
            100.0f +
            0.5f);

    BSP_DebugUART_Printf(
        "FLL1[H] LOCK=%u MEAS=%u "
        "F=%lu.%03luHz "
        "E=%c%lu.%03luHz "
        "R=%c%lu.%luHz/s "
        "Q=%lu%% G=%lu MISS=%lu\r\n",
        result->locked ?
            1U : 0U,
        result->measurement_valid ?
            1U : 0U,
        (unsigned long)(
            frequency_millihz / 1000UL),
        (unsigned long)(
            frequency_millihz % 1000UL),
        error_sign,
        (unsigned long)(
            error_absolute / 1000UL),
        (unsigned long)(
            error_absolute % 1000UL),
        rate_sign,
        (unsigned long)(
            rate_absolute / 10UL),
        (unsigned long)(
            rate_absolute % 10UL),
        (unsigned long)
            quality_percent,
        (unsigned long)
            result->lock_good_count,
        (unsigned long)
            result->invalid_count);
}

static void App_PrintDigitalPLL(
    const DigitalPLLResult *result)
{
    uint32_t frequency_millihz;
    uint32_t phase_tenths;
    uint32_t quality_percent;

    int32_t phase_error_tenths;
    int32_t frequency_error_millihz;

    uint32_t phase_error_absolute;
    uint32_t frequency_error_absolute;

    char phase_error_sign;
    char frequency_error_sign;

    if (result == 0)
    {
        return;
    }

    if (!result->valid)
    {
        BSP_DebugUART_Printf(
            "PLL1 INVALID IN=%u INIT=%u "
            "LOCK=%u MISS=%lu\r\n",
            result->input_valid ?
                1U : 0U,
            result->initialized ?
                1U : 0U,
            result->locked ?
                1U : 0U,
            (unsigned long)
                result->invalid_count);

        return;
    }

    frequency_millihz =
        (uint32_t)(
            result->frequency_hz *
            1000.0f +
            0.5f);

    phase_tenths =
        (uint32_t)(
            result->phase_deg *
            10.0f +
            0.5f);

    phase_error_tenths =
        App_FloatToSignedTenths(
            result->phase_error_deg);

    frequency_error_millihz =
        App_FloatToSignedMilli(
            result->frequency_error_hz);

    phase_error_sign =
        (phase_error_tenths < 0) ?
        '-' : '+';

    frequency_error_sign =
        (frequency_error_millihz < 0) ?
        '-' : '+';

    phase_error_absolute =
        App_AbsInt32(
            phase_error_tenths);

    frequency_error_absolute =
        App_AbsInt32(
            frequency_error_millihz);

    quality_percent =
        (uint32_t)(
            result->quality *
            100.0f +
            0.5f);

    BSP_DebugUART_Printf(
        "PLL1 LOCK=%u IN=%u "
        "F=%lu.%03luHz "
        "FE=%c%lu.%03luHz "
        "PH=%lu.%ludeg "
        "PE=%c%lu.%ludeg "
        "Q=%lu%% G=%lu MISS=%lu\r\n",
        result->locked ?
            1U : 0U,
        result->input_valid ?
            1U : 0U,
        (unsigned long)(
            frequency_millihz / 1000UL),
        (unsigned long)(
            frequency_millihz % 1000UL),
        frequency_error_sign,
        (unsigned long)(
            frequency_error_absolute /
            1000UL),
        (unsigned long)(
            frequency_error_absolute %
            1000UL),
        (unsigned long)(
            phase_tenths / 10UL),
        (unsigned long)(
            phase_tenths % 10UL),
        phase_error_sign,
        (unsigned long)(
            phase_error_absolute / 10UL),
        (unsigned long)(
            phase_error_absolute % 10UL),
        (unsigned long)
            quality_percent,
        (unsigned long)
            result->lock_count,
        (unsigned long)
            result->invalid_count);
}

static void App_PrintGoertzel(
    const char *label,
    const GoertzelResult *result)
{
    uint32_t target_millihz;
    uint32_t peak_millivolts;
    uint32_t rms_millivolts;
    uint32_t energy_tenths;

    int32_t phase_tenths;
    uint32_t phase_absolute;
    char phase_sign;

    if ((label == 0) ||
        (result == 0))
    {
        return;
    }

    if (!result->valid)
    {
        BSP_DebugUART_Printf(
            "%s INVALID IN=%u FREQ=%u "
            "SMALL=%u FAIL=%u\r\n",
            label,
            result->input_invalid ?
                1U : 0U,
            result->target_out_of_range ?
                1U : 0U,
            result->signal_too_small ?
                1U : 0U,
            result->calculation_failed ?
                1U : 0U);

        return;
    }

    target_millihz =
        (uint32_t)(
            result->target_frequency_hz *
            1000.0f +
            0.5f);

    peak_millivolts =
        App_VoltsToMillivolts(
            result->amplitude_peak_volts);

    rms_millivolts =
        App_VoltsToMillivolts(
            result->amplitude_rms_volts);

    energy_tenths =
        (uint32_t)(
            result->energy_ratio_percent *
            10.0f +
            0.5f);

    phase_tenths =
        App_FloatToSignedTenths(
            result->phase_degrees);

    phase_sign =
        (phase_tenths < 0) ?
        '-' : '+';

    phase_absolute =
        App_AbsInt32(
            phase_tenths);

    BSP_DebugUART_Printf(
        "%s T=%lu.%03luHz DET=%u "
        "VP=%lumV RMS=%lumV "
        "PH=%c%lu.%ludeg "
        "ER=%lu.%lu%%\r\n",
        label,
        (unsigned long)(
            target_millihz / 1000UL),
        (unsigned long)(
            target_millihz % 1000UL),
        result->detected ?
            1U : 0U,
        (unsigned long)
            peak_millivolts,
        (unsigned long)
            rms_millivolts,
        phase_sign,
        (unsigned long)(
            phase_absolute / 10UL),
        (unsigned long)(
            phase_absolute % 10UL),
        (unsigned long)(
            energy_tenths / 10UL),
        (unsigned long)(
            energy_tenths % 10UL));
}

static void App_PrintPhaseGain(
    const PhaseGainResult *result)
{
    uint32_t gain_ten_thousandths;
    uint32_t quality_percent;

    int32_t phase_centidegrees;
    int32_t delay_nanoseconds;

    uint32_t phase_absolute;
    uint32_t delay_absolute;

    char phase_sign;
    char delay_sign;

    if (result == 0)
    {
        return;
    }

    if (!result->valid)
    {
        BSP_DebugUART_Printf(
            "PG INVALID SMALL=%u CLIP=%u CYCLE=%u "
            "FDIFF=%u LOWQ=%u\r\n",
            result->signal_too_small ? 1U : 0U,
            result->clipped ? 1U : 0U,
            result->cycle_invalid ? 1U : 0U,
            result->frequency_mismatch ? 1U : 0U,
            result->low_quality ? 1U : 0U);

        return;
    }

    gain_ten_thousandths =
        (uint32_t)(
            result->gain_ratio *
            10000.0f +
            0.5f);

    phase_centidegrees =
        (int32_t)(
            result->phase_lag_degrees *
            100.0f +
            ((result->phase_lag_degrees >= 0.0f) ?
             0.5f : -0.5f));

    delay_nanoseconds =
        (int32_t)(
            result->time_delay_us *
            1000.0f +
            ((result->time_delay_us >= 0.0f) ?
             0.5f : -0.5f));

    phase_sign =
        (phase_centidegrees < 0) ? '-' : '+';

    delay_sign =
        (delay_nanoseconds < 0) ? '-' : '+';

    phase_absolute =
        App_AbsInt32(phase_centidegrees);

    delay_absolute =
        App_AbsInt32(delay_nanoseconds);

    quality_percent =
        (uint32_t)(
            result->quality *
            100.0f +
            0.5f);

    BSP_DebugUART_Printf(
        "PG G=%lu.%04lu "
        "PH=%c%lu.%02ludeg "
        "DT=%c%lu.%03luus Q=%lu%%\r\n",
        (unsigned long)(
            gain_ten_thousandths / 10000UL),
        (unsigned long)(
            gain_ten_thousandths % 10000UL),
        phase_sign,
        (unsigned long)(
            phase_absolute / 100UL),
        (unsigned long)(
            phase_absolute % 100UL),
        delay_sign,
        (unsigned long)(
            delay_absolute / 1000UL),
        (unsigned long)(
            delay_absolute % 1000UL),
        (unsigned long)quality_percent);
}

static void App_PrintPowerBasic(
    const PowerBasicResult *result)
{
    uint32_t voltage_rms_mv;
    uint32_t current_rms_ma;
    uint32_t apparent_power_mva;
    uint32_t phase_tenths;
    uint32_t quality_percent;

    int32_t active_power_mw;
    int32_t power_factor_thousandths;
    int32_t voltage_dc_mv;
    int32_t current_dc_ma;

    uint32_t active_power_absolute;
    uint32_t power_factor_absolute;
    uint32_t voltage_dc_absolute;
    uint32_t current_dc_absolute;

    char active_power_sign;
    char power_factor_sign;
    char voltage_dc_sign;
    char current_dc_sign;

    if (result == 0)
    {
        return;
    }

    if (!result->valid)
    {
        BSP_DebugUART_Printf(
            "PWR1 INVALID IN=%u "
            "VSM=%u ISM=%u "
            "VCL=%u ICL=%u FAIL=%u\r\n",
            result->input_invalid ?
                1U : 0U,
            result->voltage_too_small ?
                1U : 0U,
            result->current_too_small ?
                1U : 0U,
            result->voltage_clipped ?
                1U : 0U,
            result->current_clipped ?
                1U : 0U,
            result->calculation_failed ?
                1U : 0U);

        return;
    }

    voltage_rms_mv =
        (uint32_t)(
            result->voltage_rms_v *
            1000.0f +
            0.5f);

    current_rms_ma =
        (uint32_t)(
            result->current_rms_a *
            1000.0f +
            0.5f);

    active_power_mw =
        App_FloatToSignedMilli(
            result->active_power_w);

    apparent_power_mva =
        (uint32_t)(
            result->apparent_power_va *
            1000.0f +
            0.5f);

    power_factor_thousandths =
        App_FloatToSignedMilli(
            result->power_factor);

    phase_tenths =
        (uint32_t)(
            result->equivalent_phase_deg *
            10.0f +
            0.5f);

    voltage_dc_mv =
        App_FloatToSignedMilli(
            result->voltage_dc_v);

    current_dc_ma =
        App_FloatToSignedMilli(
            result->current_dc_a);

    active_power_sign =
        (active_power_mw < 0) ?
        '-' : '+';

    power_factor_sign =
        (power_factor_thousandths < 0) ?
        '-' : '+';

    voltage_dc_sign =
        (voltage_dc_mv < 0) ?
        '-' : '+';

    current_dc_sign =
        (current_dc_ma < 0) ?
        '-' : '+';

    active_power_absolute =
        App_AbsInt32(
            active_power_mw);

    power_factor_absolute =
        App_AbsInt32(
            power_factor_thousandths);

    voltage_dc_absolute =
        App_AbsInt32(
            voltage_dc_mv);

    current_dc_absolute =
        App_AbsInt32(
            current_dc_ma);

    quality_percent =
        (uint32_t)(
            result->quality *
            100.0f +
            0.5f);

    BSP_DebugUART_Printf(
        "PWR1 U=%lumV I=%lumA "
        "P=%c%lumW S=%lumVA "
        "PF=%c%lu.%03lu "
        "PH=%lu.%ludeg "
        "UDC=%c%lumV IDC=%c%lumA "
        "QL=%lu%%\r\n",
        (unsigned long)
            voltage_rms_mv,
        (unsigned long)
            current_rms_ma,
        active_power_sign,
        (unsigned long)
            active_power_absolute,
        (unsigned long)
            apparent_power_mva,
        power_factor_sign,
        (unsigned long)(
            power_factor_absolute /
            1000UL),
        (unsigned long)(
            power_factor_absolute %
            1000UL),
        (unsigned long)(
            phase_tenths / 10UL),
        (unsigned long)(
            phase_tenths % 10UL),
        voltage_dc_sign,
        (unsigned long)
            voltage_dc_absolute,
        current_dc_sign,
        (unsigned long)
            current_dc_absolute,
        (unsigned long)
            quality_percent);
}

static void App_HandleSweepEvent(
    SweepEvent event)
{
    const SweepPointResult *point;

    uint32_t requested_millihz;
    uint32_t actual_millihz;
    uint32_t gain_ten_thousandths;
    uint32_t quality_percent;

    int32_t gain_db_hundredths;
    int32_t phase_hundredths;

    uint32_t gain_db_absolute;
    uint32_t phase_absolute;

    char gain_db_sign;
    char phase_sign;

    float actual_frequency_hz;
    uint32_t restored_millihz;

    if (event == SWEEP_EVENT_NONE)
    {
        return;
    }

    if (event == SWEEP_EVENT_POINT_READY)
    {
        point =
            Sweep_GetLatestPoint(
                &s_sweep);

        if (point == 0)
        {
            return;
        }

        requested_millihz =
            (uint32_t)(
                point->
                    requested_frequency_hz *
                1000.0f +
                0.5f);

        actual_millihz =
            (uint32_t)(
                point->
                    actual_frequency_hz *
                1000.0f +
                0.5f);

        if (!point->valid)
        {
            BSP_DebugUART_Printf(
                "SWP P=%lu/%lu "
                "REQ=%lu.%03luHz "
                "ACT=%lu.%03luHz "
                "INVALID N=%lu RET=%lu\r\n",
                (unsigned long)(
                    point->point_index + 1U),
                (unsigned long)
                    s_sweep.point_count,
                (unsigned long)(
                    requested_millihz /
                    1000UL),
                (unsigned long)(
                    requested_millihz %
                    1000UL),
                (unsigned long)(
                    actual_millihz /
                    1000UL),
                (unsigned long)(
                    actual_millihz %
                    1000UL),
                (unsigned long)
                    point->valid_block_count,
                (unsigned long)
                    point->retry_count);

            return;
        }

        gain_ten_thousandths =
            (uint32_t)(
                point->gain_ratio *
                10000.0f +
                0.5f);

        gain_db_hundredths =
            (int32_t)(
                point->gain_db *
                100.0f +
                ((point->gain_db >= 0.0f) ?
                 0.5f : -0.5f));

        phase_hundredths =
            (int32_t)(
                point->phase_degrees *
                100.0f +
                ((point->phase_degrees >=
                  0.0f) ?
                 0.5f : -0.5f));

        gain_db_sign =
            (gain_db_hundredths < 0) ?
            '-' : '+';

        phase_sign =
            (phase_hundredths < 0) ?
            '-' : '+';

        gain_db_absolute =
            App_AbsInt32(
                gain_db_hundredths);

        phase_absolute =
            App_AbsInt32(
                phase_hundredths);

        quality_percent =
            (uint32_t)(
                point->quality *
                100.0f +
                0.5f);

        BSP_DebugUART_Printf(
            "SWP P=%lu/%lu "
            "REQ=%lu.%03luHz "
            "ACT=%lu.%03luHz "
            "G=%lu.%04lu "
            "DB=%c%lu.%02ludB "
            "PH=%c%lu.%02ludeg "
            "Q=%lu%% N=%lu RET=%lu\r\n",
            (unsigned long)(
                point->point_index + 1U),
            (unsigned long)
                s_sweep.point_count,
            (unsigned long)(
                requested_millihz /
                1000UL),
            (unsigned long)(
                requested_millihz %
                1000UL),
            (unsigned long)(
                actual_millihz /
                1000UL),
            (unsigned long)(
                actual_millihz %
                1000UL),
            (unsigned long)(
                gain_ten_thousandths /
                10000UL),
            (unsigned long)(
                gain_ten_thousandths %
                10000UL),
            gain_db_sign,
            (unsigned long)(
                gain_db_absolute /
                100UL),
            (unsigned long)(
                gain_db_absolute %
                100UL),
            phase_sign,
            (unsigned long)(
                phase_absolute /
                100UL),
            (unsigned long)(
                phase_absolute %
                100UL),
            (unsigned long)
                quality_percent,
            (unsigned long)
                point->valid_block_count,
            (unsigned long)
                point->retry_count);

        return;
    }

    if (event == SWEEP_EVENT_FINISHED)
    {
        /*
         * Restore the normal 1 kHz output after
         * the automatic sweep finishes.
         */
        if (!DACGenerator_StartSine(
                APP_DAC_DEFAULT_FREQUENCY_HZ,
                APP_DAC_DEFAULT_AMPLITUDE_VPP,
                APP_DAC_DEFAULT_OFFSET_V))
        {
            BSP_DebugUART_SendString(
                "ERROR: sweep restore DAC failed\r\n");

            return;
        }

        actual_frequency_hz =
            DACGenerator_GetActualFrequencyHz();

        restored_millihz =
            (uint32_t)(
                actual_frequency_hz *
                1000.0f +
                0.5f);

        BSP_DebugUART_Printf(
            "SWEEP FINISHED "
            "RESTORE=%lu.%03luHz\r\n",
            (unsigned long)(
                restored_millihz /
                1000UL),
            (unsigned long)(
                restored_millihz %
                1000UL));

        return;
    }

    if (event == SWEEP_EVENT_ERROR)
    {
        BSP_DebugUART_Printf(
            "SWEEP ERROR STATE=%u POINT=%lu\r\n",
            (unsigned int)
                Sweep_GetState(
                    &s_sweep),
            (unsigned long)
                s_sweep.point_index);
    }
}


static void App_PrintStatus(void)
{
    uint32_t adc1_mean;
    uint32_t adc2_mean;

    uint32_t adc1_dc_mv;
    uint32_t adc1_pp_mv;
    uint32_t adc1_ac_mv;

    uint32_t adc2_dc_mv;
    uint32_t adc2_pp_mv;
    uint32_t adc2_ac_mv;

    const FrequencyResult *frequency1;
    const FrequencyResult *frequency2;

    char frequency1_source;
    char frequency2_source;

    adc1_mean =
        (uint32_t)(
            s_adc1_time.mean_code +
            0.5f);

    adc2_mean =
        (uint32_t)(
            s_adc2_time.mean_code +
            0.5f);

    adc1_dc_mv =
        App_VoltsToMillivolts(
            s_adc1_time.dc_volts);

    adc1_pp_mv =
        App_VoltsToMillivolts(
            s_adc1_time.peak_to_peak_volts);

    adc1_ac_mv =
        App_VoltsToMillivolts(
            s_adc1_time.rms_ac_volts);

    adc2_dc_mv =
        App_VoltsToMillivolts(
            s_adc2_time.dc_volts);

    adc2_pp_mv =
        App_VoltsToMillivolts(
            s_adc2_time.peak_to_peak_volts);

    adc2_ac_mv =
        App_VoltsToMillivolts(
            s_adc2_time.rms_ac_volts);

    frequency1 =
        App_SelectFrequency(
            &s_adc1_frequency,
            &s_adc1_low_frequency,
            &frequency1_source);

    frequency2 =
        App_SelectFrequency(
            &s_adc2_frequency,
            &s_adc2_low_frequency,
            &frequency2_source);

    /*
     * 每一页都打印运行诊断。
     *
     * R表示当前报告页。
     */
    BSP_DebugUART_Printf(
        "SEQ=%lu R=%lu H=%lu "
        "DROP=%lu MIS=%lu ERR=%lu Q=%lu "
        "T=%lu/%luus\r\n",
        (unsigned long)s_sequence,
        (unsigned long)s_report_page,
        (unsigned long)s_buffer_half,
        (unsigned long)
            BSP_ADCPair_GetDroppedBlocks(),
        (unsigned long)
            BSP_ADCPair_GetPairMismatchCount(),
        (unsigned long)
            BSP_ADCPair_GetDmaErrorCount(),
        (unsigned long)
            BSP_ADCPair_GetQueueCount(),
        (unsigned long)s_process_us,
        (unsigned long)s_max_process_us);

    switch (s_report_page)
    {
        /*
         * 第0页：双通道基础参数和测频。
         */
        case 0U:
        {
            BSP_DebugUART_Printf(
                "A1 M=%lu DC=%lumV "
                "PP=%lumV AC=%lumV\r\n",
                (unsigned long)adc1_mean,
                (unsigned long)adc1_dc_mv,
                (unsigned long)adc1_pp_mv,
                (unsigned long)adc1_ac_mv);

            BSP_DebugUART_Printf(
                "A2 M=%lu DC=%lumV "
                "PP=%lumV AC=%lumV\r\n",
                (unsigned long)adc2_mean,
                (unsigned long)adc2_dc_mv,
                (unsigned long)adc2_pp_mv,
                (unsigned long)adc2_ac_mv);

            App_PrintOneFrequency(
                "F1",
                frequency1_source,
                frequency1);

            App_PrintOneFrequency(
                "F2",
                frequency2_source,
                frequency2);

            break;
        }

        /*
         * 第1页：FLL和Digital PLL。
         */
        case 1U:
        {
            App_PrintFLL(
                &s_adc1_fll_result);

            App_PrintDigitalPLL(
                &s_adc1_pll_result);

            break;
        }

        /*
         * 第2页：周期同步与双通道增益相位。
         */
        case 2U:
        {
            App_PrintOneCycle(
                "C1",
                &s_adc1_cycle);

            App_PrintOneCycle(
                "C2",
                &s_adc2_cycle);

            App_PrintPhaseGain(
                &s_phase_gain);

            break;
        }

        /*
         * 第3页：FFT和两个Goertzel目标。
         */
        case 3U:
        {
            App_PrintFFT(
                &s_adc1_fft);

            App_PrintGoertzel(
                "GZ1",
                &s_adc1_goertzel_1);

            App_PrintGoertzel(
                "GZ2",
                &s_adc1_goertzel_2);

            break;
        }

        /*
         * 第4页：谐波和THD。
         */
        case 4U:
        {
            App_PrintHarmonics(
                &s_adc1_harmonics,
                &s_adc1_thd);

            break;
        }

        /*
         * 第5页：波形特征。
         */
        case 5U:
        {
            App_PrintWaveformFeatures(
                &s_adc1_waveform_features);

            break;
        }

        /*
         * 第6页：原始分类和稳定分类。
         */
        case 6U:
        {
            App_PrintWaveformClassification(
                &s_adc1_waveform_classification);

            App_PrintWaveformTracking(
                &s_adc1_waveform_tracking);

            break;
        }

        /*
         * 第7页：基础功率。
         */
        case 7U:
        default:
        {
            App_PrintPowerBasic(
                &s_power_basic_result);

            break;
        }
    }

    s_report_page++;

    if (s_report_page >= 8U)
    {
        s_report_page = 0U;
    }
}

/* =========================================================
 * Public interface
 * ========================================================= */

bool App_Init(void)
{
    BSP_DebugUART_SendString("\r\nBOOT START\r\n");

    if (!BSP_Time_Init())
    {
        BSP_DebugUART_SendString("ERROR: TIM5 start failed\r\n");
        return false;
    }

    BSP_DebugUART_SendString("TIM5 OK\r\n");

    if (!BSP_ADCPair_Init())
    {
        BSP_DebugUART_SendString("ERROR: ADC pair init failed\r\n");
        return false;
    }

    BSP_DebugUART_SendString("ADC INIT OK\r\n");

    if (!LowFrequency_Init(
            &s_adc1_low_frequency,
            BOARD_ADC1_SCALE_V_PER_CODE))
    {
        BSP_DebugUART_SendString(
            "ERROR: ADC1 low frequency init failed\r\n");
        return false;
    }

    if (!LowFrequency_Init(
            &s_adc2_low_frequency,
            BOARD_ADC2_SCALE_V_PER_CODE))
    {
        BSP_DebugUART_SendString(
            "ERROR: ADC2 low frequency init failed\r\n");
        return false;
    }

    BSP_DebugUART_SendString("LOW FREQUENCY INIT OK\r\n");

    if (!FLL_Init(
            &s_adc1_fll_state))
    {
        BSP_DebugUART_SendString(
            "ERROR: FLL init failed\r\n");

        return false;
    }

    BSP_DebugUART_SendString(
        "FLL INIT OK\r\n");

    if (!DigitalPLL_Init(
            &s_adc1_pll_state))
    {
        BSP_DebugUART_SendString(
            "ERROR: digital PLL init failed\r\n");

        return false;
    }

    BSP_DebugUART_SendString(
        "DIGITAL PLL INIT OK\r\n");

    if (!FFTAnalyzer_Init())
    {
        BSP_DebugUART_SendString(
            "ERROR: FFT analyzer init failed\r\n");

        return false;
    }

    BSP_DebugUART_SendString(
        "FFT ANALYZER INIT OK\r\n");

    if (!HarmonicAnalyzer_Init())
    {
        BSP_DebugUART_SendString(
            "ERROR: harmonic analyzer init failed\r\n");

        return false;
    }

    BSP_DebugUART_SendString(
        "HARMONIC ANALYZER INIT OK\r\n");

    if (!WaveformTracker_Init(
            &s_adc1_waveform_tracker))
    {
        BSP_DebugUART_SendString(
            "ERROR: waveform tracker init failed\r\n");

        return false;
    }

    BSP_DebugUART_SendString(
        "WAVEFORM TRACKER INIT OK\r\n");

    if (!DACGenerator_Init())
    {
        BSP_DebugUART_SendString(
            "ERROR: DAC generator init failed\r\n");

        return false;
    }

    BSP_DebugUART_SendString(
        "DAC GENERATOR INIT OK\r\n");
    if (!Sweep_Init(
            &s_sweep,
            s_sweep_frequency_table_hz,
            (uint32_t)(
                sizeof(
                    s_sweep_frequency_table_hz) /
                sizeof(
                    s_sweep_frequency_table_hz[0]))))
    {
        BSP_DebugUART_SendString(
            "ERROR: sweep init failed\r\n");

        return false;
    }

    BSP_DebugUART_SendString(
        "SWEEP INIT OK\r\n");

		
    if (!DACGenerator_StartSine(
            APP_DAC_DEFAULT_FREQUENCY_HZ,
            APP_DAC_DEFAULT_AMPLITUDE_VPP,
            APP_DAC_DEFAULT_OFFSET_V))
    {
        BSP_DebugUART_SendString(
            "ERROR: DAC sine start failed\r\n");

        return false;
    }

    {
        float actual_frequency_hz;
        uint32_t frequency_millihz;

        actual_frequency_hz =
            DACGenerator_GetActualFrequencyHz();

        frequency_millihz =
            (uint32_t)(
                actual_frequency_hz *
                1000.0f +
                0.5f);

        BSP_DebugUART_Printf(
            "DAC START OK PA4 SINE=%lu.%03luHz "
            "PP=1000mV OFFSET=1650mV\r\n",
            (unsigned long)(
                frequency_millihz / 1000UL),
            (unsigned long)(
                frequency_millihz % 1000UL));
    }

    if (!BSP_ADCPair_Start())
    {
        BSP_DebugUART_SendString("ERROR: ADC pair start failed\r\n");
        return false;
    }

    BSP_DebugUART_SendString(
        "ADC START OK\r\n"
        "ADC1=PC4 ADC2=PB1 Fs=100000\r\n");

    if (!Sweep_Start(
            &s_sweep,
            BSP_Time_GetUs()))
    {
        BSP_DebugUART_SendString(
            "ERROR: sweep start failed\r\n");

        return false;
    }

    BSP_DebugUART_Printf(
        "SWEEP START POINTS=%lu "
        "SETTLE=%lums BLOCKS=%lu\r\n",
        (unsigned long)
            s_sweep.point_count,
        (unsigned long)(
            APP_SWEEP_SETTLE_TIME_US /
            1000UL),
        (unsigned long)
            APP_SWEEP_VALID_BLOCKS_PER_POINT);

    s_report_last_us =
        BSP_Time_GetUs();

    return true;

}
void App_Run(void)
{
    SweepEvent sweep_event;

    while (BSP_ADCPair_PopBlock(
               &s_adc_block))
    {
        App_ProcessAdcBlock(
            &s_adc_block);

        BSP_ADCPair_ReleaseBlock(
            &s_adc_block);

        /*
         * Sweep_Run never waits and never loops.
         * It advances at most one state step.
         */
        sweep_event =
            Sweep_Run(
                &s_sweep,
                BSP_Time_GetUs(),
                s_sequence,
                &s_phase_gain);

        App_HandleSweepEvent(
            sweep_event);
    }

    if (BSP_Time_IsElapsed(
            s_report_last_us,
            APP_PARAMETER_REFRESH_MS *
                1000UL))
    {
        s_report_last_us =
            BSP_Time_GetUs();

        App_PrintStatus();
    }
}
