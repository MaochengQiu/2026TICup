#include "fft_engine.h"
#include <math.h>
#include <string.h>

#ifndef PI_F
#define PI_F (3.14159265358979323846f)
#endif

#define FIT_MAX_DIM (2U * APP_MAX_SPECTRUM_LINES)

static float32_t s_window_tbl[APP_N_FFT];
static float32_t s_twiddle_cos[APP_N_FFT / 2U];
static float32_t s_twiddle_sin[APP_N_FFT / 2U];
static float32_t s_hann_coherent_gain = 0.5f;
static uint8_t s_fft_inited = 0U;

static uint8_t IsPowerOfTwo(uint32_t n)
{
    return (uint8_t)((n >= 2U) && ((n & (n - 1U)) == 0U));
}

void FFT_Init(void)
{
    uint32_t i;
    float32_t wsum = 0.0f;

    for (i = 0U; i < APP_N_FFT; ++i)
    {
        const float32_t w = 0.5f * (1.0f - cosf(2.0f * PI_F * (float32_t)i /
                                                (float32_t)(APP_N_FFT - 1U)));
        s_window_tbl[i] = w;
        wsum += w;
    }
    s_hann_coherent_gain = wsum / (float32_t)APP_N_FFT;

    for (i = 0U; i < APP_N_FFT / 2U; ++i)
    {
        const float32_t angle = -2.0f * PI_F * (float32_t)i / (float32_t)APP_N_FFT;
        s_twiddle_cos[i] = cosf(angle);
        s_twiddle_sin[i] = sinf(angle);
    }
    s_fft_inited = 1U;
}

void FFT_ApplyHannWindow(float32_t *data, uint32_t n)
{
    uint32_t i;
    uint32_t lim;

    if ((data == NULL) || (n == 0U))
    {
        return;
    }
    if (!s_fft_inited)
    {
        FFT_Init();
    }

    lim = (n < APP_N_FFT) ? n : APP_N_FFT;
    for (i = 0U; i < lim; ++i)
    {
        data[i] *= s_window_tbl[i];
    }
}

static uint32_t BitReverse(uint32_t value, uint32_t bits)
{
    uint32_t result = 0U;
    uint32_t b;
    for (b = 0U; b < bits; ++b)
    {
        result = (result << 1U) | (value & 1U);
        value >>= 1U;
    }
    return result;
}

static uint32_t Log2U(uint32_t n)
{
    uint32_t bits = 0U;
    while (n > 1U)
    {
        n >>= 1U;
        ++bits;
    }
    return bits;
}

void fft_radix2(float32_t *re, float32_t *im, uint32_t n)
{
    uint32_t bits;
    uint32_t i;
    uint32_t j;
    uint32_t len;
    uint32_t tw_stride;

    if ((re == NULL) || (im == NULL) || (!IsPowerOfTwo(n)) ||
        (n > APP_N_FFT) || ((APP_N_FFT % n) != 0U))
    {
        return;
    }
    if (!s_fft_inited)
    {
        FFT_Init();
    }

    bits = Log2U(n);
    for (i = 0U; i < n; ++i)
    {
        j = BitReverse(i, bits);
        if (j > i)
        {
            float32_t tr = re[i];
            float32_t ti = im[i];
            re[i] = re[j];
            im[i] = im[j];
            re[j] = tr;
            im[j] = ti;
        }
    }

    tw_stride = APP_N_FFT / n;
    for (len = 2U; len <= n; len <<= 1U)
    {
        const uint32_t half = len >> 1U;
        const uint32_t table_step = tw_stride * (n / len);
        for (i = 0U; i < n; i += len)
        {
            for (j = 0U; j < half; ++j)
            {
                const uint32_t t_idx = j * table_step;
                const uint32_t a_idx = i + j;
                const uint32_t b_idx = a_idx + half;
                const float32_t wc = s_twiddle_cos[t_idx];
                const float32_t ws = s_twiddle_sin[t_idx];
                const float32_t ar = re[a_idx];
                const float32_t ai = im[a_idx];
                const float32_t br = re[b_idx];
                const float32_t bi = im[b_idx];
                const float32_t tr = br * wc - bi * ws;
                const float32_t ti = br * ws + bi * wc;

                re[a_idx] = ar + tr;
                im[a_idx] = ai + ti;
                re[b_idx] = ar - tr;
                im[b_idx] = ai - ti;
            }
        }
    }
}

void FFT_ComputeMagnitude(const float32_t *re, const float32_t *im,
                          float32_t *mag, uint32_t n)
{
    uint32_t k;
    const uint32_t half = n / 2U;
    const float32_t scale = 1.0f / ((float32_t)n * s_hann_coherent_gain);

    if ((re == NULL) || (im == NULL) || (mag == NULL) || (n == 0U))
    {
        return;
    }
    for (k = 0U; k <= half; ++k)
    {
        float32_t m = sqrtf(re[k] * re[k] + im[k] * im[k]) * scale;
        if ((k != 0U) && (k != half))
        {
            m *= 2.0f;
        }
        mag[k] = m;
    }
}

float32_t FFT_ParabolicInterpolate(const float32_t *mag,
                                   uint32_t peak_bin, uint32_t n)
{
    float32_t alpha;
    float32_t beta;
    float32_t gamma;
    float32_t denom;
    float32_t delta;

    if ((mag == NULL) || (peak_bin == 0U) || (peak_bin + 1U >= n / 2U))
    {
        return 0.0f;
    }

    /* Log magnitude is less biased for a Hann-windowed sinusoid. */
    alpha = logf(fmaxf(mag[peak_bin - 1U], 1.0e-20f));
    beta  = logf(fmaxf(mag[peak_bin], 1.0e-20f));
    gamma = logf(fmaxf(mag[peak_bin + 1U], 1.0e-20f));
    denom = alpha - 2.0f * beta + gamma;
    if (fabsf(denom) < 1.0e-12f)
    {
        return 0.0f;
    }

    delta = 0.5f * (alpha - gamma) / denom;
    if (delta > 0.5f) delta = 0.5f;
    if (delta < -0.5f) delta = -0.5f;
    return delta;
}

static float32_t TonePower(const float32_t *samples, uint32_t n,
                           float32_t fs, float32_t freq_hz)
{
    uint32_t i;
    const float32_t omega = 2.0f * PI_F * freq_hz / fs;
    const float32_t cd = cosf(omega);
    const float32_t sd = sinf(omega);
    float32_t c = 1.0f;
    float32_t s = 0.0f;
    float32_t re = 0.0f;
    float32_t im = 0.0f;

    for (i = 0U; i < n; ++i)
    {
        const float32_t next_c = c * cd - s * sd;
        const float32_t next_s = s * cd + c * sd;
        re += samples[i] * c;
        im -= samples[i] * s;
        c = next_c;
        s = next_s;
        if ((i & 0xFFU) == 0xFFU)
        {
            const float32_t inv = 1.0f / sqrtf(c * c + s * s);
            c *= inv;
            s *= inv;
        }
    }
    return re * re + im * im;
}

float32_t FFT_RefineFrequency(const float32_t *windowed, uint32_t n,
                              float32_t fs, float32_t coarse_freq_hz,
                              float32_t half_span_hz)
{
    enum { GRID_N = 11 };
    float32_t p[GRID_N];
    float32_t f[GRID_N];
    float32_t best_p = -1.0f;
    uint32_t best_i = 0U;
    uint32_t i;
    const float32_t step = (2.0f * half_span_hz) / (float32_t)(GRID_N - 1U);

    if ((windowed == NULL) || (n == 0U) || (fs <= 0.0f))
    {
        return coarse_freq_hz;
    }

    for (i = 0U; i < GRID_N; ++i)
    {
        float32_t fi = coarse_freq_hz - half_span_hz + step * (float32_t)i;
        if (fi < 0.0f) fi = 0.0f;
        if (fi > fs * 0.5f) fi = fs * 0.5f;
        f[i] = fi;
        p[i] = TonePower(windowed, n, fs, fi);
        if (p[i] > best_p)
        {
            best_p = p[i];
            best_i = i;
        }
    }

    if ((best_i > 0U) && (best_i + 1U < GRID_N))
    {
        const float32_t a = logf(fmaxf(p[best_i - 1U], 1.0e-30f));
        const float32_t b = logf(fmaxf(p[best_i], 1.0e-30f));
        const float32_t c = logf(fmaxf(p[best_i + 1U], 1.0e-30f));
        const float32_t denom = a - 2.0f * b + c;
        if (fabsf(denom) > 1.0e-12f)
        {
            float32_t d = 0.5f * (a - c) / denom;
            if (d > 1.0f) d = 1.0f;
            if (d < -1.0f) d = -1.0f;
            return f[best_i] + d * step;
        }
    }
    return f[best_i];
}

static uint8_t SolveLinear(float32_t a[FIT_MAX_DIM][FIT_MAX_DIM],
                           float32_t b[FIT_MAX_DIM],
                           float32_t x[FIT_MAX_DIM], uint32_t dim)
{
    uint32_t col;
    uint32_t row;

    for (col = 0U; col < dim; ++col)
    {
        uint32_t pivot = col;
        float32_t pivot_abs = fabsf(a[col][col]);
        for (row = col + 1U; row < dim; ++row)
        {
            const float32_t v = fabsf(a[row][col]);
            if (v > pivot_abs)
            {
                pivot_abs = v;
                pivot = row;
            }
        }
        if (pivot_abs < 1.0e-8f)
        {
            return 0U;
        }
        if (pivot != col)
        {
            uint32_t k;
            for (k = col; k < dim; ++k)
            {
                const float32_t tmp = a[col][k];
                a[col][k] = a[pivot][k];
                a[pivot][k] = tmp;
            }
            {
                const float32_t tmp = b[col];
                b[col] = b[pivot];
                b[pivot] = tmp;
            }
        }

        for (row = col + 1U; row < dim; ++row)
        {
            uint32_t k;
            const float32_t factor = a[row][col] / a[col][col];
            a[row][col] = 0.0f;
            for (k = col + 1U; k < dim; ++k)
            {
                a[row][k] -= factor * a[col][k];
            }
            b[row] -= factor * b[col];
        }
    }

    for (row = dim; row-- > 0U; )
    {
        uint32_t k;
        float32_t sum = b[row];
        for (k = row + 1U; k < dim; ++k)
        {
            sum -= a[row][k] * x[k];
        }
        x[row] = sum / a[row][row];
    }
    return 1U;
}

uint8_t FFT_JointToneFit(const float32_t *samples, uint32_t n, float32_t fs,
                         const float32_t *freqs_hz, uint8_t tone_count,
                         float32_t *cos_coeff, float32_t *sin_coeff)
{
    float32_t normal[FIT_MAX_DIM][FIT_MAX_DIM];
    float32_t rhs[FIT_MAX_DIM];
    float32_t sol[FIT_MAX_DIM];
    float32_t osc_c[APP_MAX_SPECTRUM_LINES];
    float32_t osc_s[APP_MAX_SPECTRUM_LINES];
    float32_t rot_c[APP_MAX_SPECTRUM_LINES];
    float32_t rot_s[APP_MAX_SPECTRUM_LINES];
    float32_t phi[FIT_MAX_DIM];
    uint32_t i;
    uint32_t a;
    uint32_t b;
    uint32_t dim;
    uint8_t t;

    if ((samples == NULL) || (freqs_hz == NULL) || (cos_coeff == NULL) ||
        (sin_coeff == NULL) || (tone_count == 0U) ||
        (tone_count > APP_MAX_SPECTRUM_LINES) || (fs <= 0.0f))
    {
        return 0U;
    }

    dim = 2U * (uint32_t)tone_count;
    memset(normal, 0, sizeof(normal));
    memset(rhs, 0, sizeof(rhs));
    memset(sol, 0, sizeof(sol));

    for (t = 0U; t < tone_count; ++t)
    {
        const float32_t w = 2.0f * PI_F * freqs_hz[t] / fs;
        osc_c[t] = 1.0f;
        osc_s[t] = 0.0f;
        rot_c[t] = cosf(w);
        rot_s[t] = sinf(w);
    }

    for (i = 0U; i < n; ++i)
    {
        for (t = 0U; t < tone_count; ++t)
        {
            phi[2U * t] = osc_c[t];
            phi[2U * t + 1U] = osc_s[t];
        }
        for (a = 0U; a < dim; ++a)
        {
            rhs[a] += phi[a] * samples[i];
            for (b = a; b < dim; ++b)
            {
                normal[a][b] += phi[a] * phi[b];
            }
        }

        for (t = 0U; t < tone_count; ++t)
        {
            const float32_t nc = osc_c[t] * rot_c[t] - osc_s[t] * rot_s[t];
            const float32_t ns = osc_s[t] * rot_c[t] + osc_c[t] * rot_s[t];
            osc_c[t] = nc;
            osc_s[t] = ns;
            if ((i & 0xFFU) == 0xFFU)
            {
                const float32_t inv = 1.0f / sqrtf(nc * nc + ns * ns);
                osc_c[t] *= inv;
                osc_s[t] *= inv;
            }
        }
    }

    for (a = 0U; a < dim; ++a)
    {
        for (b = 0U; b < a; ++b)
        {
            normal[a][b] = normal[b][a];
        }
        normal[a][a] += (float32_t)n * 1.0e-7f;
    }

    if (!SolveLinear(normal, rhs, sol, dim))
    {
        return 0U;
    }

    for (t = 0U; t < tone_count; ++t)
    {
        cos_coeff[t] = sol[2U * t];
        sin_coeff[t] = sol[2U * t + 1U];
    }
    return 1U;
}

float32_t Goertzel_Mag(const float32_t *samples, uint32_t n, float32_t fs,
                       float32_t target_freq, float32_t *out_phase)
{
    const float32_t omega = 2.0f * PI_F * target_freq / fs;
    const float32_t coeff = 2.0f * cosf(omega);
    float32_t s_prev = 0.0f;
    float32_t s_prev2 = 0.0f;
    float32_t s0 = 0.0f;
    float32_t real;
    float32_t imag;
    uint32_t i;

    for (i = 0U; i < n; ++i)
    {
        s0 = samples[i] + coeff * s_prev - s_prev2;
        s_prev2 = s_prev;
        s_prev = s0;
    }
    real = s_prev - s_prev2 * cosf(omega);
    imag = s_prev2 * sinf(omega);
    if (out_phase != NULL)
    {
        *out_phase = atan2f(imag, real);
    }
    return 2.0f * sqrtf(real * real + imag * imag) /
           ((float32_t)n * s_hann_coherent_gain);
}
