#ifndef FREQ_MEAS_H
#define FREQ_MEAS_H

#include <stdint.h>

/* 当前锁定的输入频率，单位 Hz */
extern volatile float input_freq_hz;

/* 频率是否有效 */
extern volatile uint8_t freq_valid;

/* 频率是否已经锁定 */
extern volatile uint8_t freq_locked;

/* 初始化频率变量 */
void freq_meas_init(void);

/* 从 ADC 环形缓存中测一次频率并锁定 */
void freq_meas_lock_from_adc_ring(void);

#endif /* FREQ_MEAS_H */


