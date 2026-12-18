#include "wave_table.h"

#include <stddef.h>
#include <math.h>

#define WAVE_TABLE_TWO_PI           (6.28318530717958647692f)
#define WAVE_TABLE_DAC_MAX_CODE     (4095.0f)

static float WaveTable_ClampFloat(
    float value,
    float minimum,
    float maximum)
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

static bool WaveTable_CheckVoltageRange(
    float reference_voltage_v,
    float amplitude_vpp,
    float offset_v)
{
    float amplitude_peak_v;
    float minimum_voltage_v;
    float maximum_voltage_v;

    if ((reference_voltage_v <= 0.0f) ||
        (amplitude_vpp < 0.0f))
    {
        return false;
    }

    amplitude_peak_v =
        amplitude_vpp * 0.5f;

    minimum_voltage_v =
        offset_v - amplitude_peak_v;

    maximum_voltage_v =
        offset_v + amplitude_peak_v;

    /*
     * 内部DAC不能输出负电压，
     * 也不能输出高于参考电压的电压。
     */
    if ((minimum_voltage_v < 0.0f) ||
        (maximum_voltage_v >
         reference_voltage_v))
    {
        return false;
    }

    return true;
}

static uint32_t WaveTable_VoltageToCode12(
    float voltage_v,
    float reference_voltage_v)
{
    float code;

    voltage_v =
        WaveTable_ClampFloat(
            voltage_v,
            0.0f,
            reference_voltage_v);

    code =
        voltage_v /
        reference_voltage_v *
        WAVE_TABLE_DAC_MAX_CODE;

    code =
        WaveTable_ClampFloat(
            code,
            0.0f,
            WAVE_TABLE_DAC_MAX_CODE);

    return (uint32_t)(code + 0.5f);
}

bool WaveTable_GenerateSine12(
    uint32_t *output,
    uint32_t sample_count,
    float reference_voltage_v,
    float amplitude_vpp,
    float offset_v)
{
    uint32_t i;
    float amplitude_peak_v;

    if ((output == NULL) ||
        (sample_count < 4U))
    {
        return false;
    }

    if (!WaveTable_CheckVoltageRange(
            reference_voltage_v,
            amplitude_vpp,
            offset_v))
    {
        return false;
    }

    amplitude_peak_v =
        amplitude_vpp * 0.5f;

    for (i = 0U; i < sample_count; ++i)
    {
        float phase;
        float voltage;

        phase =
            WAVE_TABLE_TWO_PI *
            (float)i /
            (float)sample_count;

        voltage =
            offset_v +
            amplitude_peak_v *
            sinf(phase);

        output[i] =
            WaveTable_VoltageToCode12(
                voltage,
                reference_voltage_v);
    }

    return true;
}

bool WaveTable_GenerateTriangle12(
    uint32_t *output,
    uint32_t sample_count,
    float reference_voltage_v,
    float amplitude_vpp,
    float offset_v)
{
    uint32_t i;
    float amplitude_peak_v;

    if ((output == NULL) ||
        (sample_count < 4U))
    {
        return false;
    }

    if (!WaveTable_CheckVoltageRange(
            reference_voltage_v,
            amplitude_vpp,
            offset_v))
    {
        return false;
    }

    amplitude_peak_v =
        amplitude_vpp * 0.5f;

    for (i = 0U; i < sample_count; ++i)
    {
        float phase;
        float normalized;
        float voltage;

        /*
         * phase范围：
         *
         * 0.0 <= phase < 1.0
         */
        phase =
            (float)i /
            (float)sample_count;

        /*
         * normalized范围：
         *
         * -1.0～+1.0
         *
         * 一个周期：
         *
         * 0 -> +1 -> 0 -> -1 -> 0
         */
        if (phase < 0.25f)
        {
            normalized =
                phase * 4.0f;
        }
        else if (phase < 0.75f)
        {
            normalized =
                2.0f -
                phase * 4.0f;
        }
        else
        {
            normalized =
                phase * 4.0f -
                4.0f;
        }

        voltage =
            offset_v +
            amplitude_peak_v *
            normalized;

        output[i] =
            WaveTable_VoltageToCode12(
                voltage,
                reference_voltage_v);
    }

    return true;
}

bool WaveTable_GenerateSquare12(
    uint32_t *output,
    uint32_t sample_count,
    float reference_voltage_v,
    float amplitude_vpp,
    float offset_v,
    float duty_cycle_percent)
{
    uint32_t i;
    uint32_t high_sample_count;

    float amplitude_peak_v;
    float high_voltage_v;
    float low_voltage_v;

    uint32_t high_code;
    uint32_t low_code;

    if ((output == NULL) ||
        (sample_count < 4U) ||
        (duty_cycle_percent <= 0.0f) ||
        (duty_cycle_percent >= 100.0f))
    {
        return false;
    }

    if (!WaveTable_CheckVoltageRange(
            reference_voltage_v,
            amplitude_vpp,
            offset_v))
    {
        return false;
    }

    amplitude_peak_v =
        amplitude_vpp * 0.5f;

    high_voltage_v =
        offset_v +
        amplitude_peak_v;

    low_voltage_v =
        offset_v -
        amplitude_peak_v;

    high_code =
        WaveTable_VoltageToCode12(
            high_voltage_v,
            reference_voltage_v);

    low_code =
        WaveTable_VoltageToCode12(
            low_voltage_v,
            reference_voltage_v);

    high_sample_count =
        (uint32_t)(
            (float)sample_count *
            duty_cycle_percent /
            100.0f +
            0.5f);

    /*
     * 保证一个周期至少有一个高电平点
     * 和一个低电平点。
     */
    if (high_sample_count < 1U)
    {
        high_sample_count = 1U;
    }

    if (high_sample_count >= sample_count)
    {
        high_sample_count =
            sample_count - 1U;
    }

    for (i = 0U; i < sample_count; ++i)
    {
        if (i < high_sample_count)
        {
            output[i] = high_code;
        }
        else
        {
            output[i] = low_code;
        }
    }

    return true;
}
