#ifndef __INTERFERENCE_H__
#define __INTERFERENCE_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "app_config.h"

typedef enum
{
    PROCESS_NORMAL = 0,
    PROCESS_INTERFERENCE_CANCEL,
    PROCESS_INVALID_CLIPPED
} ProcessMode_t;

uint32_t Interference_CountClipped(const uint16_t *samples, uint32_t n,
                                   uint16_t low_code, uint16_t high_code);

ProcessMode_t Interference_Classify(const float32_t *mag, uint32_t n_fft,
                                    float32_t fs, float32_t band_lo,
                                    float32_t band_hi, uint32_t clip_count,
                                    float32_t *jammer_freq,
                                    float32_t *jammer_mag);

/* Retained for compatibility. Measurement output is formed by band-limited
 * harmonic reconstruction, so this function is not required in the main path. */
void Interference_NotchSpectrum(float32_t *mag, uint32_t n_fft,
                                float32_t fs, float32_t jammer_freq);

#ifdef __cplusplus
}
#endif
#endif
