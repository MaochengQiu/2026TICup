#include "calibration.h"
#include <math.h>

typedef struct
{
    float32_t freq_hz;
    float32_t forward_gain; /* ADC peak voltage / BNC input peak voltage */
} CalPoint_t;

/* Input-referred calibration with the added 8x hardware amplifier.
 * Previous measured forward gain was 0.9765 V/V; the complete chain is now
 * 0.9765 x 8 = 7.8120 V/V. Upp, Urms and spectrum amplitudes are therefore
 * referred back to the signal-generator/BNC input.
 * Recalibrate individual high-frequency points when reference data is available. */
static const CalPoint_t g_cal_table[] =
{
    {  10000.0f, 7.8120f },
    {  50000.0f, 7.8120f },
    { 100000.0f, 7.8120f },
    { 200000.0f, 7.8120f },
    { 300000.0f, 7.8120f },
    { 350000.0f, 7.8120f },
    { 400000.0f, 7.8120f },
    { 425000.0f, 7.8120f },
    { 450000.0f, 7.8120f },
    { 475000.0f, 7.8120f },
    { 500000.0f, 7.8120f }
};

#define CAL_TABLE_LEN ((uint32_t)(sizeof(g_cal_table) / sizeof(g_cal_table[0])))

float32_t Calibration_GetForwardGain(float32_t freq_hz)
{
    uint32_t i;

    if (freq_hz <= g_cal_table[0].freq_hz)
    {
        return g_cal_table[0].forward_gain;
    }
    if (freq_hz >= g_cal_table[CAL_TABLE_LEN - 1U].freq_hz)
    {
        return g_cal_table[CAL_TABLE_LEN - 1U].forward_gain;
    }

    for (i = 0U; i + 1U < CAL_TABLE_LEN; ++i)
    {
        const float32_t f0 = g_cal_table[i].freq_hz;
        const float32_t f1 = g_cal_table[i + 1U].freq_hz;
        if ((freq_hz >= f0) && (freq_hz <= f1))
        {
            const float32_t t = (freq_hz - f0) / (f1 - f0);
            return g_cal_table[i].forward_gain +
                   (g_cal_table[i + 1U].forward_gain - g_cal_table[i].forward_gain) * t;
        }
    }

    return APP_FIXED_ANALOG_GAIN;
}

float32_t Calibration_ApplyGain(float32_t freq_hz, float32_t adc_value_v)
{
    const float32_t gain = Calibration_GetForwardGain(freq_hz);
    if ((!isfinite(gain)) || (fabsf(gain) < 1.0e-6f))
    {
        return 0.0f;
    }
    return adc_value_v / gain;
}
