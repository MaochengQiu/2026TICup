#include "waveform_classifier.h"

#include <stddef.h>
#include <string.h>

/*
 * 最终最高分低于该值时，
 * 不强行分类。
 */
#define WAVEFORM_CLASSIFIER_MIN_SCORE \
    (0.55f)

/*
 * 第一名与第二名之间的分差过小时，
 * 认为结果存在歧义。
 */
#define WAVEFORM_CLASSIFIER_MIN_MARGIN \
    (0.08f)

static float32_t WaveformClassifier_Clamp01(
    float32_t value)
{
    if (value < 0.0f)
    {
        return 0.0f;
    }

    if (value > 1.0f)
    {
        return 1.0f;
    }

    return value;
}

/*
 * 区间评分。
 *
 * value位于minimum～maximum时得1分。
 * 超出区间后，在margin范围内线性下降。
 */
static float32_t WaveformClassifier_ScoreRange(
    float32_t value,
    float32_t minimum,
    float32_t maximum,
    float32_t margin)
{
    if ((value >= minimum) &&
        (value <= maximum))
    {
        return 1.0f;
    }

    if (margin <= 0.0f)
    {
        return 0.0f;
    }

    if (value < minimum)
    {
        if (value <=
            minimum - margin)
        {
            return 0.0f;
        }

        return
            (value -
             (minimum - margin)) /
            margin;
    }

    if (value >=
        maximum + margin)
    {
        return 0.0f;
    }

    return
        ((maximum + margin) -
         value) /
        margin;
}

static float32_t WaveformClassifier_CalculateSineScore(
    const WaveformFeaturesResult *features)
{
    float32_t score;

    score = 0.0f;

    /*
     * 正弦波核心特征：
     *
     * THD接近0；
     * H2/H3接近0；
     * CF约1.414；
     * 基波占总RMS接近100%。
     */
    score +=
        0.30f *
        WaveformClassifier_ScoreRange(
            features->thd_percent,
            0.0f,
            1.0f,
            4.0f);

    score +=
        0.20f *
        WaveformClassifier_ScoreRange(
            features->h3_percent,
            0.0f,
            1.0f,
            4.0f);

    score +=
        0.10f *
        WaveformClassifier_ScoreRange(
            features->h2_percent,
            0.0f,
            1.0f,
            4.0f);

    score +=
        0.15f *
        WaveformClassifier_ScoreRange(
            features->crest_factor,
            1.30f,
            1.55f,
            0.20f);

    score +=
        0.15f *
        WaveformClassifier_ScoreRange(
            features->
                fundamental_rms_share_percent,
            95.0f,
            103.0f,
            8.0f);

    score +=
        0.05f *
        WaveformClassifier_ScoreRange(
            features->duty_deviation_percent,
            0.0f,
            5.0f,
            10.0f);

    score +=
        0.05f *
        WaveformClassifier_ScoreRange(
            features->peak_symmetry_percent,
            90.0f,
            100.0f,
            20.0f);

    return
        WaveformClassifier_Clamp01(score);
}

static float32_t WaveformClassifier_CalculateTriangleScore(
    const WaveformFeaturesResult *features)
{
    float32_t score;

    score = 0.0f;

    /*
     * 三角波核心特征：
     *
     * H3约11%；
     * H5约4%；
     * THD约12%；
     * CF约1.73；
     * 偶次谐波很小。
     */
    score +=
        0.25f *
        WaveformClassifier_ScoreRange(
            features->thd_percent,
            8.0f,
            18.0f,
            8.0f);

    score +=
        0.25f *
        WaveformClassifier_ScoreRange(
            features->h3_percent,
            7.0f,
            16.0f,
            8.0f);

    score +=
        0.15f *
        WaveformClassifier_ScoreRange(
            features->h5_percent,
            2.0f,
            7.0f,
            5.0f);

    score +=
        0.15f *
        WaveformClassifier_ScoreRange(
            features->crest_factor,
            1.55f,
            1.95f,
            0.35f);

    score +=
        0.10f *
        WaveformClassifier_ScoreRange(
            features->
                even_harmonic_rss_percent,
            0.0f,
            3.0f,
            8.0f);

    score +=
        0.05f *
        WaveformClassifier_ScoreRange(
            features->duty_deviation_percent,
            0.0f,
            5.0f,
            10.0f);

    score +=
        0.05f *
        WaveformClassifier_ScoreRange(
            features->peak_symmetry_percent,
            85.0f,
            100.0f,
            20.0f);

    return
        WaveformClassifier_Clamp01(score);
}

static float32_t WaveformClassifier_CalculateSquareScore(
    const WaveformFeaturesResult *features)
{
    float32_t score;

    score = 0.0f;

    /*
     * 50%方波核心特征：
     *
     * H3约33%；
     * H5约20%；
     * THD10约43%；
     * CF约1；
     * 偶次谐波很小。
     */
    score +=
        0.25f *
        WaveformClassifier_ScoreRange(
            features->thd_percent,
            32.0f,
            55.0f,
            15.0f);

    score +=
        0.25f *
        WaveformClassifier_ScoreRange(
            features->h3_percent,
            25.0f,
            40.0f,
            15.0f);

    score +=
        0.15f *
        WaveformClassifier_ScoreRange(
            features->h5_percent,
            14.0f,
            27.0f,
            12.0f);

    score +=
        0.15f *
        WaveformClassifier_ScoreRange(
            features->crest_factor,
            0.85f,
            1.20f,
            0.35f);

    score +=
        0.10f *
        WaveformClassifier_ScoreRange(
            features->
                even_harmonic_rss_percent,
            0.0f,
            4.0f,
            10.0f);

    score +=
        0.05f *
        WaveformClassifier_ScoreRange(
            features->duty_deviation_percent,
            0.0f,
            5.0f,
            10.0f);

    score +=
        0.05f *
        WaveformClassifier_ScoreRange(
            features->peak_symmetry_percent,
            85.0f,
            100.0f,
            20.0f);

    return
        WaveformClassifier_Clamp01(score);
}

static float32_t WaveformClassifier_CalculatePulseScore(
    const WaveformFeaturesResult *features)
{
    float32_t score;
    float32_t dominant_h2_score;

    score = 0.0f;

    dominant_h2_score = 0.0f;

    if (features->
        dominant_harmonic_order == 2U)
    {
        dominant_h2_score = 1.0f;
    }

    /*
     * 非50%矩形脉冲核心特征：
     *
     * 占空比偏离50%；
     * 正负峰值不对称；
     * 偶次谐波明显；
     * H2通常很强。
     */
    score +=
        0.25f *
        WaveformClassifier_ScoreRange(
            features->duty_deviation_percent,
            7.0f,
            45.0f,
            7.0f);

    score +=
        0.15f *
        WaveformClassifier_ScoreRange(
            features->peak_symmetry_percent,
            0.0f,
            85.0f,
            15.0f);

    score +=
        0.20f *
        WaveformClassifier_ScoreRange(
            features->
                even_harmonic_rss_percent,
            5.0f,
            120.0f,
            10.0f);

    score +=
        0.15f *
        WaveformClassifier_ScoreRange(
            features->h2_percent,
            3.0f,
            120.0f,
            10.0f);

    score +=
        0.15f *
        WaveformClassifier_ScoreRange(
            features->thd_percent,
            15.0f,
            150.0f,
            15.0f);

    score +=
        0.05f *
        WaveformClassifier_ScoreRange(
            features->
                fundamental_rms_share_percent,
            0.0f,
            95.0f,
            8.0f);

    score +=
        0.05f *
        dominant_h2_score;

    return
        WaveformClassifier_Clamp01(score);
}

bool WaveformClassifier_Calculate(
    const WaveformFeaturesResult *features,
    WaveformClassifierResult *result)
{
    WaveformType best_type;

    float32_t best_score;
    float32_t second_best_score;
    float32_t score_margin;

    if (result == NULL)
    {
        return false;
    }

    memset(
        result,
        0,
        sizeof(*result));

    result->type =
        WAVEFORM_TYPE_UNKNOWN;

    if ((features == NULL) ||
        (!features->valid))
    {
        result->input_invalid = true;
        return false;
    }

    /*
     * 三角波和方波分类至少需要H5。
     *
     * 当基波频率过高、Nyquist限制导致
     * 可用谐波不足时，不强行分类。
     */
    if (features->
        available_harmonic_order < 5U)
    {
        result->insufficient_harmonics = true;
        return false;
    }

    result->sine_score =
        WaveformClassifier_CalculateSineScore(
            features);

    result->triangle_score =
        WaveformClassifier_CalculateTriangleScore(
            features);

    result->square_score =
        WaveformClassifier_CalculateSquareScore(
            features);

    result->pulse_score =
        WaveformClassifier_CalculatePulseScore(
            features);

    /*
     * 三角波和50%方波理论上偶次谐波很小。
     *
     * 如果H2、偶次RSS或占空比偏差很大，
     * 对这两类分数施加惩罚。
     *
     * 这一项也能避免把锯齿波错误识别成方波。
     */
    if ((features->h2_percent > 3.0f) ||
        (features->
         even_harmonic_rss_percent > 5.0f) ||
        (features->
         duty_deviation_percent > 7.0f))
    {
        result->triangle_score *= 0.25f;
        result->square_score *= 0.25f;
    }

    /*
     * 对称且占空比接近50%的波形，
     * 不应轻易判为脉冲。
     */
    if ((features->
         duty_deviation_percent < 5.0f) &&
        (features->
         peak_symmetry_percent > 85.0f))
    {
        result->pulse_score *= 0.25f;
    }

    /*
     * 找到第一名和第二名。
     */
    best_type =
        WAVEFORM_TYPE_SINE;

    best_score =
        result->sine_score;

    second_best_score = 0.0f;

    if (result->triangle_score >
        best_score)
    {
        second_best_score =
            best_score;

        best_score =
            result->triangle_score;

        best_type =
            WAVEFORM_TYPE_TRIANGLE;
    }
    else if (result->triangle_score >
             second_best_score)
    {
        second_best_score =
            result->triangle_score;
    }

    if (result->square_score >
        best_score)
    {
        second_best_score =
            best_score;

        best_score =
            result->square_score;

        best_type =
            WAVEFORM_TYPE_SQUARE;
    }
    else if (result->square_score >
             second_best_score)
    {
        second_best_score =
            result->square_score;
    }

    if (result->pulse_score >
        best_score)
    {
        second_best_score =
            best_score;

        best_score =
            result->pulse_score;

        best_type =
            WAVEFORM_TYPE_PULSE;
    }
    else if (result->pulse_score >
             second_best_score)
    {
        second_best_score =
            result->pulse_score;
    }

    score_margin =
        best_score -
        second_best_score;

    if (score_margin < 0.0f)
    {
        score_margin = 0.0f;
    }

    result->best_score =
        best_score;

    result->second_best_score =
        second_best_score;

    result->score_margin =
        score_margin;

    /*
     * 置信度同时考虑：
     *
     * 最高分本身是否足够高；
     * 第一名与第二名是否拉开距离。
     */
    result->confidence =
        WaveformClassifier_Clamp01(
            0.65f * best_score +
            0.35f * score_margin);

    result->valid = true;

    if ((best_score <
         WAVEFORM_CLASSIFIER_MIN_SCORE) ||
        (score_margin <
         WAVEFORM_CLASSIFIER_MIN_MARGIN))
    {
        result->ambiguous = true;
        result->type =
            WAVEFORM_TYPE_UNKNOWN;

        return true;
    }

    result->type =
        best_type;

    return true;
}

const char *WaveformClassifier_GetTypeName(
    WaveformType type)
{
    switch (type)
    {
        case WAVEFORM_TYPE_SINE:
            return "SINE";

        case WAVEFORM_TYPE_TRIANGLE:
            return "TRIANGLE";

        case WAVEFORM_TYPE_SQUARE:
            return "SQUARE";

        case WAVEFORM_TYPE_PULSE:
            return "PULSE";

        case WAVEFORM_TYPE_UNKNOWN:
        default:
            return "UNKNOWN";
    }
}
