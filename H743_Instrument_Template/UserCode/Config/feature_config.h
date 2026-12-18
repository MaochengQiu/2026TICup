#ifndef FEATURE_CONFIG_H
#define FEATURE_CONFIG_H

/*
 * 当前阶段只验证时间模块。
 * ADC代码下一步再打开。
 */

#define FEATURE_ADC_DUAL_INDEPENDENT    1
#define FEATURE_TIME_DOMAIN             1
#define FEATURE_FREQUENCY               1
#define FEATURE_CYCLE_SYNC              1

#define FEATURE_FFT                     1
#define FEATURE_THD                     1
#define FEATURE_SINGLE_DFT              1
#define FEATURE_GOERTZEL                1
#define FEATURE_FLL                     1

#define FEATURE_WAVEFORM_FEATURES       1
#define FEATURE_WAVEFORM_CLASSIFIER     1
#define FEATURE_SIGNAL_SEPARATOR        0
#define FEATURE_WAVEFORM_TRACKER        1

#define FEATURE_DIGITAL_PLL             1
#define FEATURE_SOGI_PLL                0
#define FEATURE_LOCKIN                  0

#define FEATURE_POWER                   1
#define FEATURE_DAC_GENERATOR           1
#define FEATURE_DDS                     0
#define FEATURE_SWEEP                   1
#define FEATURE_AUTO_RANGE              0
#define FEATURE_IMPEDANCE               0

#define FEATURE_SCREEN                  0
#define FEATURE_BLUETOOTH               0
#define FEATURE_DEBUG_UART              1

#endif
