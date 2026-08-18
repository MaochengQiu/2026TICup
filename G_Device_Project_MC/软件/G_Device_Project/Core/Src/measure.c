#include "measure.h"
#include "fft_engine.h"
#include "calibration.h"
#include <math.h>
#include <string.h>

#ifndef PI_F
#define PI_F (3.14159265358979323846f)
#endif

#define PEAK_WORK_CAPACITY          (48U)
#define PEAK_MIN_SEPARATION_BINS    (5U)
#define PEAK_RELATIVE_THRESHOLD     (0.0030f)
#define PEAK_NOISE_FACTOR           (5.0f)
#define HARMONIC_TOLERANCE_BINS     (3.0f)
#define FUNDAMENTAL_MIN_RELATIVE_MAG (0.0200f)

typedef struct
{
    uint32_t bin;
    float32_t mag;
} Peak_t;

static float32_t s_x_ac[APP_N_FFT];
static float32_t s_windowed[APP_N_FFT];
static float32_t s_re[APP_N_FFT];
static float32_t s_im[APP_N_FFT];
static float32_t s_mag[APP_N_FFT / 2U + 1U];

#ifdef HOST_TEST
static uint32_t DwtNow(void) { return 0U; }
static uint32_t DwtToUs(uint32_t c) { (void)c; return 0U; }
#else
static uint32_t DwtNow(void) { return DWT->CYCCNT; }
static uint32_t DwtToUs(uint32_t c)
{
    return (uint32_t)((uint64_t)c * 1000000ULL / (uint64_t)SystemCoreClock);
}
#endif

static void InsertPeakDescending(Peak_t *peaks, uint32_t *count,
                                 uint32_t capacity, uint32_t bin, float32_t mag)
{
    uint32_t pos;
    uint32_t c = *count;

    if ((c == capacity) && (mag <= peaks[c - 1U].mag))
    {
        return;
    }
    if (c < capacity)
    {
        ++c;
    }
    pos = c - 1U;
    while ((pos > 0U) && (peaks[pos - 1U].mag < mag))
    {
        peaks[pos] = peaks[pos - 1U];
        --pos;
    }
    peaks[pos].bin = bin;
    peaks[pos].mag = mag;
    *count = c;
}

static uint32_t DetectPeaks(uint32_t lo_bin, uint32_t hi_bin,
                            Peak_t *out, uint32_t out_capacity)
{
    Peak_t work[PEAK_WORK_CAPACITY];
    uint32_t work_count = 0U;
    uint32_t out_count = 0U;
    uint32_t k;
    float32_t sum = 0.0f;
    float32_t max_mag = 0.0f;
    float32_t threshold;

    for (k = lo_bin; k <= hi_bin; ++k)
    {
        sum += s_mag[k];
        if (s_mag[k] > max_mag) max_mag = s_mag[k];
    }
    threshold = fmaxf(max_mag * PEAK_RELATIVE_THRESHOLD,
                      (sum / (float32_t)(hi_bin - lo_bin + 1U)) * PEAK_NOISE_FACTOR);

    /* Include exact range-boundary bins. Both neighbours are valid because
     * the caller clamps hi_bin below Nyquist. */
    if (lo_bin < 1U) lo_bin = 1U;
    if (hi_bin > (APP_N_FFT / 2U - 1U)) hi_bin = APP_N_FFT / 2U - 1U;
    for (k = lo_bin; k <= hi_bin; ++k)
    {
        if ((s_mag[k] >= threshold) &&
            (s_mag[k] > s_mag[k - 1U]) && (s_mag[k] >= s_mag[k + 1U]))
        {
            InsertPeakDescending(work, &work_count, PEAK_WORK_CAPACITY, k, s_mag[k]);
        }
    }

    /* Non-maximum suppression removes Hann sidelobe/local-lobe duplicates. */
    for (k = 0U; (k < work_count) && (out_count < out_capacity); ++k)
    {
        uint32_t j;
        uint8_t separated = 1U;
        for (j = 0U; j < out_count; ++j)
        {
            const uint32_t d = (work[k].bin > out[j].bin) ?
                               (work[k].bin - out[j].bin) : (out[j].bin - work[k].bin);
            if (d <= PEAK_MIN_SEPARATION_BINS)
            {
                separated = 0U;
                break;
            }
        }
        if (separated)
        {
            out[out_count++] = work[k];
        }
    }

    /* Sort selected peaks by frequency for deterministic harmonic searches. */
    for (k = 1U; k < out_count; ++k)
    {
        Peak_t v = out[k];
        uint32_t j = k;
        while ((j > 0U) && (out[j - 1U].bin > v.bin))
        {
            out[j] = out[j - 1U];
            --j;
        }
        out[j] = v;
    }
    return out_count;
}

static uint32_t ChooseFundamentalPeak(const Peak_t *peaks, uint32_t count,
                                      float32_t delta_f, float32_t band_hi)
{
    uint32_t i;
    uint32_t strongest_i = 0U;
    float32_t strongest_mag;
    uint32_t best_i = 0U;
    uint32_t best_matches = 0U;
    uint8_t have_supported_candidate = 0U;

    if (count == 0U) return 0U;

    strongest_mag = peaks[0].mag;
    for (i = 1U; i < count; ++i)
    {
        if (peaks[i].mag > strongest_mag)
        {
            strongest_mag = peaks[i].mag;
            strongest_i = i;
        }
    }

    /* A clean single tone must remain the strongest peak. A lower-frequency
     * candidate is accepted as a weak fundamental only when its own magnitude
     * is at least 2% of the strongest peak and another detected line supports
     * an integer harmonic relation. This rejects quantisation/noise
     * subharmonics while preserving the intended weak-fundamental case. */
    best_i = strongest_i;
    for (i = 0U; i < count; ++i)
    {
        const float32_t fi = (float32_t)peaks[i].bin * delta_f;
        uint32_t matches = 0U;
        uint32_t j;

        if ((fi <= 0.0f) ||
            (peaks[i].mag < strongest_mag * FUNDAMENTAL_MIN_RELATIVE_MAG))
        {
            continue;
        }

        for (j = i + 1U; j < count; ++j)
        {
            const float32_t fj = (float32_t)peaks[j].bin * delta_f;
            const uint32_t order = (uint32_t)(fj / fi + 0.5f);
            if ((order >= 2U) &&
                ((float32_t)order * fi <= band_hi + 2.0f * delta_f))
            {
                const float32_t expected = (float32_t)order * fi;
                const float32_t tol = fmaxf(HARMONIC_TOLERANCE_BINS * delta_f,
                                            expected * 0.0025f);
                if (fabsf(fj - expected) <= tol)
                {
                    ++matches;
                }
            }
        }

        if (matches > 0U)
        {
            if ((!have_supported_candidate) ||
                (matches > best_matches) ||
                ((matches == best_matches) && (peaks[i].bin < peaks[best_i].bin)))
            {
                have_supported_candidate = 1U;
                best_matches = matches;
                best_i = i;
            }
        }
    }
    return best_i;
}

static int32_t FindPeakNear(const Peak_t *peaks, uint32_t count,
                            float32_t target_hz, float32_t delta_f)
{
    uint32_t i;
    int32_t best = -1;
    float32_t best_err = 1.0e30f;
    const float32_t tol = fmaxf(HARMONIC_TOLERANCE_BINS * delta_f,
                                target_hz * 0.0025f);

    for (i = 0U; i < count; ++i)
    {
        const float32_t f = (float32_t)peaks[i].bin * delta_f;
        const float32_t e = fabsf(f - target_hz);
        if ((e <= tol) && (e < best_err))
        {
            best_err = e;
            best = (int32_t)i;
        }
    }
    return best;
}

static float32_t EvalReconstructed(const SpectrumLine_t *lines, uint8_t count,
                                   float32_t t)
{
    uint8_t k;
    float32_t y = 0.0f;
    for (k = 0U; k < count; ++k)
    {
        const float32_t a = 2.0f * PI_F * lines[k].freq_hz * t;
        y += lines[k].cos_coeff_v * cosf(a) + lines[k].sin_coeff_v * sinf(a);
    }
    return y;
}

void Measure_Process(const uint16_t *raw_frame, uint32_t n, float32_t fs,
                     float32_t band_lo, float32_t band_hi,
                     uint8_t cycles_to_show, MeasureResult_t *out)
{
    uint32_t i;
    uint32_t t_start;
    uint32_t t0;
    uint32_t t1;
    float32_t mean_code = 0.0f;
    float32_t sumsq = 0.0f;
    uint16_t code_min = 0xFFFFU;
    uint16_t code_max = 0U;
    uint32_t lo_bin;
    uint32_t hi_bin;
    uint32_t half;
    float32_t delta_f;
    Peak_t peaks[APP_MAX_PEAK_CANDIDATES];
    uint32_t peak_count;
    uint32_t f0_peak_index;
    uint16_t orders[APP_MAX_SPECTRUM_LINES];
    float32_t fit_freqs[APP_MAX_SPECTRUM_LINES];
    float32_t fit_cos[APP_MAX_SPECTRUM_LINES];
    float32_t fit_sin[APP_MAX_SPECTRUM_LINES];
    uint8_t line_count = 0U;

    if ((raw_frame == NULL) || (out == NULL) || (n != APP_N_FFT) || (fs <= 0.0f))
    {
        return;
    }
    if ((cycles_to_show != 1U) && (cycles_to_show != 3U))
    {
        cycles_to_show = 1U;
    }

    memset(out, 0, sizeof(*out));
    t_start = DwtNow();

    for (i = 0U; i < n; ++i)
    {
        mean_code += (float32_t)raw_frame[i];
        if (raw_frame[i] < code_min) code_min = raw_frame[i];
        if (raw_frame[i] > code_max) code_max = raw_frame[i];
    }
    mean_code /= (float32_t)n;

    for (i = 0U; i < n; ++i)
    {
        const float32_t v = APP_ADC_CODE_TO_VOLT((float32_t)raw_frame[i] - mean_code);
        s_x_ac[i] = v;
        sumsq += v * v;
    }
    out->upp_raw_v = APP_ADC_CODE_TO_VOLT((float32_t)(code_max - code_min)) /
                     APP_FIXED_ANALOG_GAIN;
    out->urms_raw_v = sqrtf(sumsq / (float32_t)n) / APP_FIXED_ANALOG_GAIN;

    out->clip_count = Interference_CountClipped(raw_frame, n,
                         (uint16_t)(APP_ADC_FULL_SCALE_CODE * 0.02f),
                         (uint16_t)(APP_ADC_FULL_SCALE_CODE * 0.98f));

    memcpy(s_windowed, s_x_ac, n * sizeof(float32_t));
    FFT_ApplyHannWindow(s_windowed, n);
    memcpy(s_re, s_windowed, n * sizeof(float32_t));
    memset(s_im, 0, n * sizeof(float32_t));

    t0 = DwtNow();
    fft_radix2(s_re, s_im, n);
    t1 = DwtNow();
    out->fft_time_us = DwtToUs(t1 - t0);
    FFT_ComputeMagnitude(s_re, s_im, s_mag, n);

    out->mode = Interference_Classify(s_mag, n, fs, band_lo, band_hi,
                                      out->clip_count,
                                      &out->jammer_freq_hz,
                                      &out->jammer_amp_adc_v);
    if (out->mode == PROCESS_INVALID_CLIPPED)
    {
        out->total_time_us = DwtToUs(DwtNow() - t_start);
        return;
    }

    delta_f = fs / (float32_t)n;
    half = n / 2U;
    /* Include FFT bins whose interpolation lobes straddle the requested
     * 10 kHz and 500 kHz boundaries. */
    lo_bin = (uint32_t)floorf(band_lo / delta_f);
    hi_bin = (uint32_t)ceilf(band_hi / delta_f);
    if (lo_bin < 1U) lo_bin = 1U;
    if (hi_bin >= half) hi_bin = half - 1U;
    if (lo_bin + 2U >= hi_bin)
    {
        out->total_time_us = DwtToUs(DwtNow() - t_start);
        return;
    }

    peak_count = DetectPeaks(lo_bin, hi_bin, peaks, APP_MAX_PEAK_CANDIDATES);
    if (peak_count == 0U)
    {
        out->total_time_us = DwtToUs(DwtNow() - t_start);
        return;
    }

    f0_peak_index = ChooseFundamentalPeak(peaks, peak_count, delta_f, band_hi);
    {
        const uint32_t f0_bin = peaks[f0_peak_index].bin;
        const float32_t coarse = ((float32_t)f0_bin +
                                  FFT_ParabolicInterpolate(s_mag, f0_bin, n)) * delta_f;
        out->f0_hz = FFT_RefineFrequency(s_windowed, n, fs, coarse, 0.65f * delta_f);
    }

    orders[line_count] = 1U;
    fit_freqs[line_count] = out->f0_hz;
    ++line_count;

    {
        const uint32_t max_order = (uint32_t)floorf(band_hi / out->f0_hz);
        uint32_t order;
        for (order = 2U;
             (order <= max_order) && (line_count < APP_MAX_SPECTRUM_LINES);
             ++order)
        {
            const float32_t target = out->f0_hz * (float32_t)order;
            const int32_t pidx = FindPeakNear(peaks, peak_count, target, delta_f);
            if (pidx >= 0)
            {
                orders[line_count] = (uint16_t)order;
                fit_freqs[line_count] = target; /* lock to exact harmonic relation */
                ++line_count;
            }
        }
    }

    if (!FFT_JointToneFit(s_x_ac, n, fs, fit_freqs, line_count, fit_cos, fit_sin))
    {
        out->total_time_us = DwtToUs(DwtNow() - t_start);
        return;
    }

    out->n_lines = line_count;
    for (i = 0U; i < line_count; ++i)
    {
        SpectrumLine_t *line = &out->lines[i];
        const float32_t c = Calibration_ApplyGain(fit_freqs[i], fit_cos[i]);
        const float32_t s = Calibration_ApplyGain(fit_freqs[i], fit_sin[i]);
        line->freq_hz = fit_freqs[i];
        line->harmonic_order = orders[i];
        line->cos_coeff_v = c;
        line->sin_coeff_v = s;
        line->amp_v = sqrtf(c * c + s * s);
        line->phase_rad = atan2f(c, s);
    }

    {
        uint32_t p;
        float32_t min_v = 1.0e30f;
        float32_t max_v = -1.0e30f;
        float32_t rms_sum = 0.0f;
        float32_t energy_sum = 0.0f;
        const float32_t period = 1.0f / out->f0_hz;

        for (p = 0U; p < APP_RECON_ANALYSIS_POINTS; ++p)
        {
            const float32_t t = period * (float32_t)p /
                                (float32_t)APP_RECON_ANALYSIS_POINTS;
            const float32_t y = EvalReconstructed(out->lines, out->n_lines, t);
            if (y < min_v) min_v = y;
            if (y > max_v) max_v = y;
            rms_sum += y * y;
        }
        for (i = 0U; i < out->n_lines; ++i)
        {
            energy_sum += out->lines[i].amp_v * out->lines[i].amp_v;
        }
        out->upp_recon_v = max_v - min_v;
        out->urms_v = sqrtf(rms_sum / (float32_t)APP_RECON_ANALYSIS_POINTS);
        out->urms_energy_v = sqrtf(0.5f * energy_sum);
    }

    {
        uint16_t p;
        const float32_t total_t = (float32_t)cycles_to_show / out->f0_hz;
        for (p = 0U; p < APP_WAVEFORM_POINTS; ++p)
        {
            const float32_t t = total_t * (float32_t)p /
                                (float32_t)(APP_WAVEFORM_POINTS - 1U);
            out->waveform[p] = EvalReconstructed(out->lines, out->n_lines, t);
        }
        out->waveform_len = APP_WAVEFORM_POINTS;
    }

    out->total_time_us = DwtToUs(DwtNow() - t_start);
}
