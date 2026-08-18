#include "interference.h"
#include <math.h>

uint32_t Interference_CountClipped(const uint16_t *samples, uint32_t n,
                                   uint16_t low_code, uint16_t high_code)
{
    uint32_t i;
    uint32_t count = 0U;
    if (samples == 0) return 0U;
    for (i = 0U; i < n; ++i)
    {
        if ((samples[i] <= low_code) || (samples[i] >= high_code))
        {
            ++count;
        }
    }
    return count;
}

ProcessMode_t Interference_Classify(const float32_t *mag, uint32_t n_fft,
                                    float32_t fs, float32_t band_lo,
                                    float32_t band_hi, uint32_t clip_count,
                                    float32_t *jammer_freq,
                                    float32_t *jammer_mag)
{
    uint32_t k;
    uint32_t in_lo;
    uint32_t in_hi;
    uint32_t guard_lo;
    uint32_t half;
    float32_t in_peak = 0.0f;
    float32_t guard_peak = 0.0f;
    uint32_t guard_peak_bin = 0U;
    float32_t guard_mean = 0.0f;
    uint32_t guard_count = 0U;
    const float32_t df = fs / (float32_t)n_fft;

    if (jammer_freq != 0) *jammer_freq = 0.0f;
    if (jammer_mag != 0) *jammer_mag = 0.0f;

    if ((mag == 0) || (n_fft < 8U) || (fs <= 0.0f))
    {
        return PROCESS_NORMAL;
    }
    if (clip_count > (n_fft / 1000U + 2U))
    {
        return PROCESS_INVALID_CLIPPED;
    }

    half = n_fft / 2U;
    in_lo = (uint32_t)ceilf(band_lo / df);
    in_hi = (uint32_t)floorf(band_hi / df);
    guard_lo = (uint32_t)ceilf(APP_GUARD_BAND_LO_HZ / df);
    if (in_lo < 1U) in_lo = 1U;
    if (in_hi >= half) in_hi = half - 1U;
    if (guard_lo >= half) return PROCESS_NORMAL;

    for (k = in_lo; k <= in_hi; ++k)
    {
        if (mag[k] > in_peak) in_peak = mag[k];
    }
    for (k = guard_lo; k < half; ++k)
    {
        guard_mean += mag[k];
        ++guard_count;
        if (mag[k] > guard_peak)
        {
            guard_peak = mag[k];
            guard_peak_bin = k;
        }
    }
    if (guard_count != 0U) guard_mean /= (float32_t)guard_count;

    if ((guard_peak > guard_mean * 8.0f) &&
        (guard_peak > fmaxf(in_peak * 0.03f, 0.001f)))
    {
        if (jammer_freq != 0) *jammer_freq = (float32_t)guard_peak_bin * df;
        if (jammer_mag != 0) *jammer_mag = guard_peak;
        return PROCESS_INTERFERENCE_CANCEL;
    }
    return PROCESS_NORMAL;
}

void Interference_NotchSpectrum(float32_t *mag, uint32_t n_fft,
                                float32_t fs, float32_t jammer_freq)
{
    int32_t k0;
    int32_t dk;
    if ((mag == 0) || (fs <= 0.0f) || (jammer_freq <= 0.0f)) return;
    k0 = (int32_t)(jammer_freq * (float32_t)n_fft / fs + 0.5f);
    for (dk = -2; dk <= 2; ++dk)
    {
        const int32_t k = k0 + dk;
        if ((k > 0) && (k < (int32_t)(n_fft / 2U))) mag[k] = 0.0f;
    }
}
