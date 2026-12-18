#ifndef DAC_GENERATOR_H
#define DAC_GENERATOR_H

#include <stdbool.h>

bool DACGenerator_Init(void);

bool DACGenerator_StartSine(
    float frequency_hz,
    float amplitude_vpp,
    float offset_v);

bool DACGenerator_StartTriangle(
    float frequency_hz,
    float amplitude_vpp,
    float offset_v);

bool DACGenerator_StartSquare(
    float frequency_hz,
    float amplitude_vpp,
    float offset_v,
    float duty_cycle_percent);

void DACGenerator_Stop(void);

bool DACGenerator_IsRunning(void);

float DACGenerator_GetActualFrequencyHz(void);

#endif
