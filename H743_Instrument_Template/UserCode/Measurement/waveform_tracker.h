#ifndef WAVEFORM_TRACKER_H
#define WAVEFORM_TRACKER_H

#include <stdint.h>
#include <stdbool.h>

#include "arm_math.h"
#include "app_config.h"
#include "waveform_classifier.h"

typedef struct
{
    /*
     * 最近若干次被跟踪器接受的类型。
     *
     * 无效、歧义或低置信度结果会存为UNKNOWN。
     */
    WaveformType type_history[
        APP_WAVEFORM_TRACKER_WINDOW_SIZE];

    float32_t confidence_history[
        APP_WAVEFORM_TRACKER_WINDOW_SIZE];

    uint32_t write_index;
    uint32_t sample_count;

    WaveformType stable_type;
    float32_t stable_confidence;

} WaveformTracker;

typedef struct
{
    bool valid;
    bool ready;
    bool changed;
    bool accepted_current;

    uint32_t window_count;

    WaveformType accepted_type;
    WaveformType candidate_type;
    WaveformType stable_type;

    uint32_t candidate_votes;
    uint32_t stable_votes;
    uint32_t unknown_votes;

    float32_t candidate_confidence;
    float32_t stable_confidence;

} WaveformTrackerResult;

bool WaveformTracker_Init(
    WaveformTracker *tracker);

bool WaveformTracker_Update(
    WaveformTracker *tracker,
    const WaveformClassifierResult *classification,
    WaveformTrackerResult *result);

#endif
