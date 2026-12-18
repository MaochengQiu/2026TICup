#ifndef FFT_ANALYZER_H
#define FFT_ANALYZER_H

#include <stdint.h>
#include <stdbool.h>

#include "arm_math.h"

typedef struct
{
    bool valid;

    bool signal_too_small;
    bool peak_at_boundary;

    uint32_t fft_size;
    uint32_t peak_bin;

    float32_t sample_rate_hz;
    float32_t bin_width_hz;

    /*
     * 插值后的频点位置，例如：
     *
     * 10.237
     */
    float32_t peak_bin_position;

    float32_t peak_frequency_hz;

    /*
     * 正弦峰值，不是峰峰值。
     */
    float32_t peak_amplitude_volts;

    float32_t peak_rms_volts;

    /*
     * 去直流前的ADC平均电压。
     */
    float32_t dc_volts;

    float32_t window_coherent_gain;

} FFTAnalyzerResult;

bool FFTAnalyzer_Init(void);

bool FFTAnalyzer_Calculate(
    const uint16_t *samples,
    uint32_t sample_count,
    uint32_t sample_rate_hz,
    float32_t scale_v_per_code,
    FFTAnalyzerResult *result);

/*
 * 为后续谐波分析模块预留。
 *
 * 每个元素表示该频点的正弦峰值电压。
 */
const float32_t *
FFTAnalyzer_GetAmplitudeSpectrum(void);

uint32_t
FFTAnalyzer_GetSpectrumBinCount(void);

#endif
