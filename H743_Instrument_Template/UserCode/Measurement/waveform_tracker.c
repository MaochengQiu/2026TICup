#include "waveform_tracker.h"

#include <stddef.h>
#include <string.h>

#define WAVEFORM_TRACKER_TYPE_COUNT \
    ((uint32_t)WAVEFORM_TYPE_PULSE + 1U)

static bool WaveformTracker_IsKnownType(
    WaveformType type)
{
    return
        (type >= WAVEFORM_TYPE_SINE) &&
        (type <= WAVEFORM_TYPE_PULSE);
}

bool WaveformTracker_Init(
    WaveformTracker *tracker)
{
    uint32_t i;

    if (tracker == NULL)
    {
        return false;
    }

    if ((APP_WAVEFORM_TRACKER_WINDOW_SIZE == 0U) ||
        (APP_WAVEFORM_TRACKER_ENTER_VOTES >
         APP_WAVEFORM_TRACKER_WINDOW_SIZE) ||
        (APP_WAVEFORM_TRACKER_SWITCH_VOTES >
         APP_WAVEFORM_TRACKER_WINDOW_SIZE) ||
        (APP_WAVEFORM_TRACKER_UNKNOWN_VOTES >
         APP_WAVEFORM_TRACKER_WINDOW_SIZE))
    {
        return false;
    }

    memset(
        tracker,
        0,
        sizeof(*tracker));

    for (i = 0U;
         i < APP_WAVEFORM_TRACKER_WINDOW_SIZE;
         ++i)
    {
        tracker->type_history[i] =
            WAVEFORM_TYPE_UNKNOWN;

        tracker->confidence_history[i] =
            0.0f;
    }

    tracker->stable_type =
        WAVEFORM_TYPE_UNKNOWN;

    return true;
}

bool WaveformTracker_Update(
    WaveformTracker *tracker,
    const WaveformClassifierResult *classification,
    WaveformTrackerResult *result)
{
    uint32_t i;
    uint32_t type_index;

    uint32_t votes[
        WAVEFORM_TRACKER_TYPE_COUNT];

    float32_t confidence_sum[
        WAVEFORM_TRACKER_TYPE_COUNT];

    WaveformType accepted_type;
    WaveformType candidate_type;
    WaveformType previous_stable_type;

    float32_t accepted_confidence;
    float32_t candidate_confidence;

    uint32_t candidate_votes;

    if ((tracker == NULL) ||
        (result == NULL))
    {
        return false;
    }

    memset(
        result,
        0,
        sizeof(*result));

    memset(
        votes,
        0,
        sizeof(votes));

    memset(
        confidence_sum,
        0,
        sizeof(confidence_sum));

    accepted_type =
        WAVEFORM_TYPE_UNKNOWN;

    accepted_confidence = 0.0f;

    /*
     * 只有满足以下条件的原始分类才进入投票：
     *
     * 1. 分类结果有效；
     * 2. 不是歧义结果；
     * 3. 类型不是UNKNOWN；
     * 4. 置信度达到最低要求。
     */
    if ((classification != NULL) &&
        classification->valid &&
        (!classification->ambiguous) &&
        WaveformTracker_IsKnownType(
            classification->type) &&
        (classification->confidence >=
         APP_WAVEFORM_TRACKER_MIN_CONFIDENCE))
    {
        accepted_type =
            classification->type;

        accepted_confidence =
            classification->confidence;

        result->accepted_current = true;
    }

    result->accepted_type =
        accepted_type;

    /*
     * 写入环形历史窗口。
     */
    tracker->type_history[
        tracker->write_index] =
        accepted_type;

    tracker->confidence_history[
        tracker->write_index] =
        accepted_confidence;

    tracker->write_index++;

    if (tracker->write_index >=
        APP_WAVEFORM_TRACKER_WINDOW_SIZE)
    {
        tracker->write_index = 0U;
    }

    if (tracker->sample_count <
        APP_WAVEFORM_TRACKER_WINDOW_SIZE)
    {
        tracker->sample_count++;
    }

    /*
     * 统计窗口内各类型票数和平均置信度。
     */
    for (i = 0U;
         i < tracker->sample_count;
         ++i)
    {
        WaveformType history_type;
        uint32_t history_index;

        history_type =
            tracker->type_history[i];

        history_index =
            (uint32_t)history_type;

        if (history_index >=
            WAVEFORM_TRACKER_TYPE_COUNT)
        {
            history_index =
                (uint32_t)
                WAVEFORM_TYPE_UNKNOWN;
        }

        votes[history_index]++;

        confidence_sum[history_index] +=
            tracker->confidence_history[i];
    }

    /*
     * 寻找票数最高的有效波形类型。
     */
    candidate_type =
        WAVEFORM_TYPE_UNKNOWN;

    candidate_votes = 0U;

    for (type_index =
             (uint32_t)WAVEFORM_TYPE_SINE;
         type_index <=
             (uint32_t)WAVEFORM_TYPE_PULSE;
         ++type_index)
    {
        if (votes[type_index] >
            candidate_votes)
        {
            candidate_votes =
                votes[type_index];

            candidate_type =
                (WaveformType)type_index;
        }
    }

    candidate_confidence = 0.0f;

    if ((candidate_type !=
         WAVEFORM_TYPE_UNKNOWN) &&
        (candidate_votes > 0U))
    {
        candidate_confidence =
            confidence_sum[
                (uint32_t)candidate_type] /
            (float32_t)candidate_votes;
    }

    previous_stable_type =
        tracker->stable_type;

    /*
     * 初次确定波形：
     * 3/5即可进入。
     */
    if (tracker->stable_type ==
        WAVEFORM_TYPE_UNKNOWN)
    {
        if ((candidate_type !=
             WAVEFORM_TYPE_UNKNOWN) &&
            (candidate_votes >=
             APP_WAVEFORM_TRACKER_ENTER_VOTES))
        {
            tracker->stable_type =
                candidate_type;
        }
    }
    else
    {
        /*
         * 大量UNKNOWN票表示信号消失、
         * 分类无效或置信度过低。
         */
        if (votes[
                (uint32_t)
                WAVEFORM_TYPE_UNKNOWN] >=
            APP_WAVEFORM_TRACKER_UNKNOWN_VOTES)
        {
            tracker->stable_type =
                WAVEFORM_TYPE_UNKNOWN;
        }
        /*
         * 从一种有效波形切换到另一种波形，
         * 要求更严格的4/5票。
         */
        else if ((candidate_type !=
                  WAVEFORM_TYPE_UNKNOWN) &&
                 (candidate_type !=
                  tracker->stable_type) &&
                 (candidate_votes >=
                  APP_WAVEFORM_TRACKER_SWITCH_VOTES))
        {
            tracker->stable_type =
                candidate_type;
        }
    }

    tracker->stable_confidence = 0.0f;

    if (WaveformTracker_IsKnownType(
            tracker->stable_type))
    {
        uint32_t stable_index;
        uint32_t stable_vote_count;

        stable_index =
            (uint32_t)tracker->stable_type;

        stable_vote_count =
            votes[stable_index];

        if (stable_vote_count > 0U)
        {
            tracker->stable_confidence =
                confidence_sum[stable_index] /
                (float32_t)stable_vote_count;
        }
    }

    result->valid = true;

    result->ready =
        (tracker->sample_count >=
         APP_WAVEFORM_TRACKER_ENTER_VOTES);

    result->changed =
        (previous_stable_type !=
         tracker->stable_type);

    result->window_count =
        tracker->sample_count;

    result->candidate_type =
        candidate_type;

    result->stable_type =
        tracker->stable_type;

    result->candidate_votes =
        candidate_votes;

    result->unknown_votes =
        votes[
            (uint32_t)
            WAVEFORM_TYPE_UNKNOWN];

    result->candidate_confidence =
        candidate_confidence;

    result->stable_confidence =
        tracker->stable_confidence;

    if (WaveformTracker_IsKnownType(
            tracker->stable_type))
    {
        result->stable_votes =
            votes[
                (uint32_t)
                tracker->stable_type];
    }

    return true;
}
