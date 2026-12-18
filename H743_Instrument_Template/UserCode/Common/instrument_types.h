#ifndef INSTRUMENT_TYPES_H
#define INSTRUMENT_TYPES_H

#include <stdint.h>
#include <stdbool.h>

typedef enum
{
    INST_ERROR_NONE = 0,

    INST_ERROR_NO_DATA,
    INST_ERROR_DMA_OVERRUN,
    INST_ERROR_DMA_ERROR,
    INST_ERROR_PAIR_MISMATCH,

    INST_ERROR_CLIPPED,
    INST_ERROR_TOO_SMALL,
    INST_ERROR_UNSTABLE,

    INST_ERROR_BAD_ARGUMENT,
    INST_ERROR_NOT_READY,
    INST_ERROR_TIMEOUT,
    INST_ERROR_INTERNAL
} InstrumentErrorCode;

typedef struct
{
    bool valid;
    InstrumentErrorCode error_code;

    /*
     * 0.0 ~ 1.0
     *
     * 1.0 表示结果质量很好，
     * 0.0 表示结果不可用。
     */
    float quality;
} MeasurementStatus;

typedef struct
{
    float offset_code;
    float scale_v_per_code;
    float gain_correction;
    float phase_correction_rad;
} AdcChannelCalibration;

/*
 * 双独立ADC配对数据块。
 *
 * ADC1和ADC2使用同一个TIM2 TRGO，
 * 但是使用两条独立DMA Stream。
 *
 * 当两路对应的半缓冲都完成后，
 * 才生成一个AdcPairBlock。
 */
typedef struct
{
    uint32_t sequence;

    /*
     * 两路对应半缓冲都完成时的时间戳。
     * 当前表示数据块完成时间，而不是第一个采样点时间。
     */
    uint32_t timestamp_us;

    uint32_t sample_rate_hz;
    uint32_t sample_count;

    /*
     * 0：DMA前半区
     * 1：DMA后半区
     */
    uint8_t buffer_half;

    /*
     * 用于判断缓冲区是否已被DMA重新覆盖。
     */
    uint32_t generation;

    bool overwritten;

    const uint16_t *adc1_data;
    const uint16_t *adc2_data;

} AdcPairBlock;


#endif
