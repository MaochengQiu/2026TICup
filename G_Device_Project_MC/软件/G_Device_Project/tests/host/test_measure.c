#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include <string.h>
#include "app_config.h"
#include "fft_engine.h"
#include "measure.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static uint16_t raw[APP_N_FFT];

typedef struct {
    float f0;
    int n;
    int order[3];
    float amp[3];
    float phase[3];
    float jammer_freq;
    float jammer_adc_peak;
} Case;

static float signal_value(const Case *c, double t)
{
    int k;
    double y=0;
    for(k=0;k<c->n;k++) y += c->amp[k]*sin(2.0*M_PI*c->f0*c->order[k]*t+c->phase[k]);
    return (float)y;
}

static void make_raw(const Case *c)
{
    uint32_t i;
    for(i=0;i<APP_N_FFT;i++) {
        double t=(double)i/(double)APP_FS_HZ;
        double adc=1.65 + APP_FIXED_ANALOG_GAIN*signal_value(c,t);
        if(c->jammer_freq>0) adc += c->jammer_adc_peak*sin(2.0*M_PI*c->jammer_freq*t+0.2);
        long code=lround(adc/APP_ADC_VREF_VOLT*APP_ADC_FULL_SCALE_CODE);
        if (code < 0) code = 0;
        if (code > APP_ADC_FULL_SCALE_CODE) code = APP_ADC_FULL_SCALE_CODE;
        raw[i]=(uint16_t)code;
    }
}

static void exact_metrics(const Case *c, float *upp, float *rms)
{
    int i;
    double mn=1e9,mx=-1e9,ss=0;
    const int n=200000;
    for(i=0;i<n;i++) {
        double t=(double)i/(double)n/(double)c->f0;
        double y=signal_value(c,t);
        if (y < mn) mn = y;
        if (y > mx) mx = y;
        ss += y * y;
    }
    *upp=(float)(mx-mn); *rms=(float)sqrt(ss/n);
}

static int run_case(const char *name, const Case *c, float band_hi, int expect_interf)
{
    MeasureResult_t r;
    float eupp,erms;
    int fail=0,k;
    make_raw(c);
    exact_metrics(c,&eupp,&erms);
    Measure_Process(raw,APP_N_FFT,APP_FS_HZ,10000.0f,band_hi,1,&r);
    printf("%s: f0=%.3f lines=%u Upp=%.6f/%.6f RMS=%.6f/%.6f mode=%d\n",
           name,r.f0_hz,r.n_lines,r.upp_recon_v,eupp,r.urms_v,erms,r.mode);
    if(fabs(r.f0_hz-c->f0)>700.0f) { printf("  FAIL f0\n"); fail=1; }
    if(r.n_lines!=(uint8_t)c->n) { printf("  FAIL lines\n"); fail=1; }
    if(fabs(r.upp_recon_v-eupp)>0.0045f) { printf("  FAIL Upp err %.6f\n",fabs(r.upp_recon_v-eupp)); fail=1; }
    if(fabs(r.urms_v-erms)>0.0035f) { printf("  FAIL RMS err %.6f\n",fabs(r.urms_v-erms)); fail=1; }
    for(k=0;k<c->n && k<r.n_lines;k++) {
        printf("  line%d order=%u f=%.2f A=%.6f expected=%.6f\n",k,r.lines[k].harmonic_order,r.lines[k].freq_hz,r.lines[k].amp_v,c->amp[k]);
        if(r.lines[k].harmonic_order!=(uint16_t)c->order[k] || fabs(r.lines[k].amp_v-c->amp[k])>0.0035f) {
            printf("  FAIL line %d\n",k); fail=1;
        }
    }
    if(expect_interf && r.mode!=PROCESS_INTERFERENCE_CANCEL) { printf("  FAIL interference classify\n"); fail=1; }
    return fail;
}


static int run_single_tone(const char *name, float freq_hz)
{
    Case c = {0};
    c.f0 = freq_hz;
    c.n = 1;
    c.order[0] = 1;
    c.amp[0] = 0.040f;
    c.phase[0] = 0.37f;
    return run_case(name, &c, 500000.0f, 0);
}

int main(void)
{
    int fail=0;
    Case a={10500.0f,3,{1,3,4},{0.025f,0.080f,0.050f},{0.3f,-0.7f,1.1f},0,0};
    Case b={123400.0f,3,{1,2,4},{0.070f,0.030f,0.020f},{-0.4f,0.9f,0.2f},0,0};
    Case c={100000.0f,3,{1,3,4},{0.050f,0.025f,0.015f},{0.1f,0.8f,-0.5f},750000.0f,0.040f};
    Case d={197300.0f,2,{1,2,0},{0.020f,0.090f,0},{1.0f,-0.2f,0},0,0};
    FFT_Init();
    fail |= run_case("example_1_3_4",&a,200000.0f,0);
    fail |= run_case("upper_band_1_2_4",&b,500000.0f,0);
    fail |= run_case("jammer_guard",&c,500000.0f,1);
    fail |= run_case("weak_fundamental",&d,500000.0f,0);

    /* Exact lower/upper boundaries and frequencies that previously selected
     * quantisation subharmonics. */
    fail |= run_single_tone("edge_10k", 10000.0f);
    fail |= run_single_tone("edge_20k", 20000.0f);
    fail |= run_single_tone("edge_190k", 190000.0f);
    fail |= run_single_tone("edge_200k", 200000.0f);
    fail |= run_single_tone("single_300k", 300000.0f);
    fail |= run_single_tone("edge_500k", 500000.0f);

    if (APP_TASK1_BAND_HI_HZ < 500000.0f)
    {
        puts("  FAIL TASK1 does not cover 500 kHz");
        fail = 1;
    }

    if(fail) return 1;
    puts("ALL HOST ALGORITHM TESTS PASSED");
    return 0;
}
