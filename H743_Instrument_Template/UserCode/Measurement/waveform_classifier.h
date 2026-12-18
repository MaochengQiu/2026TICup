#ifndef WAVEFORM_CLASSIFIER_H
#define WAVEFORM_CLASSIFIER_H

#include <stdint.h>
#include <stdbool.h>

#include "arm_math.h"
#include "waveform_features.h"

typedef enum
{
    WAVEFORM_TYPE_UNKNOWN = 0,

    WAVEFORM_TYPE_SINE,
    WAVEFORM_TYPE_TRIANGLE,
    WAVEFORM_TYPE_SQUARE,
    WAVEFORM_TYPE_PULSE

} WaveformType;

typedef struct
{
    /*
     * valid表示输入特征有效且谐波数量足够。
     *
     * valid为true时，type仍可能是UNKNOWN，
     * 这表示输入有效，但分类分数不够明确。
     */
    bool valid;

    bool input_invalid;
    bool insufficient_harmonics;
    bool ambiguous;

    WaveformType type;

    /*
     * 0～1。
     */
    float32_t confidence;

    /*
     * 各候选类型原始分数，范围0～1。
     */
    float32_t sine_score;
    float32_t triangle_score;
    float32_t square_score;
    float32_t pulse_score;

    float32_t best_score;
    float32_t second_best_score;
    float32_t score_margin;

} WaveformClassifierResult;

bool WaveformClassifier_Calculate(
    const WaveformFeaturesResult *features,
    WaveformClassifierResult *result);

const char *WaveformClassifier_GetTypeName(
    WaveformType type);

#endif
