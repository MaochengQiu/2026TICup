#ifndef WAVEFORM_FEATURES_H
#define WAVEFORM_FEATURES_H

#include <stdint.h>
#include <stdbool.h>

#include "arm_math.h"

#include "time_domain.h"
#include "cycle_sync.h"
#include "harmonic_analyzer.h"
#include "thd.h"

/*
 * 波形分类之前的统一特征集合。
 *
 * 当前模块只提取特征，不决定波形类型。
 */
typedef struct
{
    bool valid;

    bool input_invalid;
    bool time_invalid;
    bool cycle_invalid;
    bool harmonic_invalid;
    bool thd_invalid;
    bool signal_too_small;

    uint32_t available_harmonic_order;

    /*
     * 除基波以外，幅值最大的谐波次数。
     */
    uint32_t dominant_harmonic_order;

    float32_t fundamental_frequency_hz;

    float32_t dc_volts;
    float32_t peak_to_peak_volts;
    float32_t rms_ac_volts;

    /*
     * 相对于块平均值的正、负峰值。
     */
    float32_t positive_peak_volts;
    float32_t negative_peak_volts;
    float32_t absolute_peak_volts;

    /*
     * 峰值因数：
     *
     * crest_factor =
     * absolute_peak / AC_RMS
     */
    float32_t crest_factor;

    /*
     * 正负峰值对称度，范围0～100%。
     *
     * symmetry =
     * min(positive_peak, negative_peak)
     * /
     * max(positive_peak, negative_peak)
     */
    float32_t peak_symmetry_percent;

    float32_t duty_cycle_percent;

    /*
     * 与50%占空比之间的偏差。
     */
    float32_t duty_deviation_percent;

    /*
     * 基波RMS在总交流RMS中的比例。
     */
    float32_t fundamental_rms_share_percent;

    /*
     * 常用单次谐波比例。
     */
    float32_t h2_percent;
    float32_t h3_percent;
    float32_t h5_percent;

    /*
     * 偶次谐波和奇次谐波分别做RSS合成。
     *
     * odd中不包括基波，只包括H3、H5……
     */
    float32_t even_harmonic_rss_percent;
    float32_t odd_harmonic_rss_percent;

    float32_t dominant_harmonic_percent;

    float32_t thd_percent;

} WaveformFeaturesResult;

bool WaveformFeatures_Calculate(
    const TimeDomainResult *time_result,
    const CycleSyncResult *cycle_result,
    const HarmonicAnalyzerResult *harmonics,
    const THDResult *thd,
    float32_t scale_v_per_code,
    WaveformFeaturesResult *result);

#endif
