#include "low_frequency.h"

#include <stddef.h>
#include <string.h>

bool LowFrequency_Init(
    LowFrequencyEstimator *estimator,
    float scale_v_per_code)
{
    if ((estimator == NULL) ||
        (scale_v_per_code <= 0.0f))
    {
        return false;
    }

    /*
     * 原始采样率必须可以整除抽取倍数。
     *
     * 当前：
     * 100000 / 10 = 10000 S/s
     */
    if ((APP_ADC_SAMPLE_RATE_HZ %
         APP_LOW_FREQ_DECIMATION_FACTOR) != 0U)
    {
        return false;
    }

    memset(estimator, 0, sizeof(*estimator));

    estimator->scale_v_per_code =
        scale_v_per_code;

    estimator->output_sample_rate_hz =
        APP_LOW_FREQ_SAMPLE_RATE_HZ;

    return true;
}

bool LowFrequency_PushBlock(
    LowFrequencyEstimator *estimator,
    const uint16_t *samples,
    uint32_t sample_count)
{
    uint32_t i;
    bool new_window;

    if ((estimator == NULL) ||
        (samples == NULL) ||
        (sample_count == 0U))
    {
        return false;
    }

    new_window = false;

    for (i = 0U; i < sample_count; ++i)
    {
        uint32_t average_code;

        /*
         * 累计原始ADC采样点。
         */
        estimator->accumulator += samples[i];
        estimator->accumulator_count++;

        /*
         * 尚未累计满10点。
         */
        if (estimator->accumulator_count <
            APP_LOW_FREQ_DECIMATION_FACTOR)
        {
            continue;
        }

        /*
         * 10点平均，并进行四舍五入。
         */
        average_code =
            (estimator->accumulator +
             APP_LOW_FREQ_DECIMATION_FACTOR / 2U) /
            APP_LOW_FREQ_DECIMATION_FACTOR;

        estimator->accumulator = 0U;
        estimator->accumulator_count = 0U;

        estimator->samples[
            estimator->window_index] =
            (uint16_t)average_code;

        estimator->window_index++;

        /*
         * 4096点窗口尚未填满。
         */
        if (estimator->window_index <
            APP_LOW_FREQ_WINDOW_SAMPLES)
        {
            continue;
        }

        /*
         * 使用临时结果进行计算。
         *
         * 只有新窗口通过质量检查后，
         * 才覆盖之前保存的正常结果。
         */
        {
            TimeDomainResult candidate_time;
            FrequencyResult candidate_frequency;

            bool candidate_accepted;

            memset(
                &candidate_time,
                0,
                sizeof(candidate_time));

            memset(
                &candidate_frequency,
                0,
                sizeof(candidate_frequency));

            candidate_accepted = false;

            /*
             * 先进行时域计算。
             */
            if (TimeDomain_Calculate(
                    estimator->samples,
                    APP_LOW_FREQ_WINDOW_SAMPLES,
                    estimator->scale_v_per_code,
                    &candidate_time))
            {
                /*
                 * 再进行频率计算。
                 */
                if (Frequency_Calculate(
                        estimator->samples,
                        APP_LOW_FREQ_WINDOW_SAMPLES,
                        estimator->output_sample_rate_hz,
                        &candidate_time,
                        &candidate_frequency))
                {
                    /*
                     * 频率必须有效，并且质量必须达到门限。
                     */
                    if (candidate_frequency.valid &&
                        (candidate_frequency.quality >=
                         APP_LOW_FREQ_MIN_ACCEPT_QUALITY))
                    {
                        candidate_accepted = true;
                    }
                }
            }

            estimator->window_sequence++;

            /*
             * 新窗口合格：
             * 保存新结果，并清零连续坏窗口数量。
             */
            if (candidate_accepted)
            {
                estimator->time_result =
                    candidate_time;

                estimator->frequency_result =
                    candidate_frequency;

                estimator->has_result = true;
                estimator->bad_window_count = 0U;
            }
            else
            {
                /*
                 * 新窗口不合格。
                 */
                if (estimator->bad_window_count <
                    APP_LOW_FREQ_BAD_WINDOW_LIMIT)
                {
                    estimator->bad_window_count++;
                }

                /*
                 * 已有一个正常结果时：
                 * 前两个坏窗口继续保留上次好结果。
                 *
                 * 连续达到三个坏窗口后：
                 * 清除低频有效状态。
                 */
                if ((!estimator->has_result) ||
                    (estimator->bad_window_count >=
                     APP_LOW_FREQ_BAD_WINDOW_LIMIT))
                {
                    estimator->frequency_result =
                        candidate_frequency;

                    estimator->has_result = false;
                }
            }
        }

        /*
         * 开始累计下一个4096点低频窗口。
         */
        estimator->window_index = 0U;

        new_window = true;
    }

    return new_window;
}

bool LowFrequency_HasResult(
    const LowFrequencyEstimator *estimator)
{
    if (estimator == NULL)
    {
        return false;
    }

    return estimator->has_result;
}

const FrequencyResult *LowFrequency_GetResult(
    const LowFrequencyEstimator *estimator)
{
    if ((estimator == NULL) ||
        (!estimator->has_result))
    {
        return NULL;
    }

    return &estimator->frequency_result;
}

uint32_t LowFrequency_GetWindowSequence(
    const LowFrequencyEstimator *estimator)
{
    if (estimator == NULL)
    {
        return 0U;
    }

    return estimator->window_sequence;
}
