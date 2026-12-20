#ifndef DAC_PROC_H
#define DAC_PROC_H

#include <stdint.h>
#include "phase_calc.h"

/* DAC DMA 输出缓冲区
 * 定义在 dac_proc.c
 */
extern uint16_t dac_buf[DAC_BUF_SIZE];

/* DAC 输出初始化 */
void dac_proc_init(void);

/* 填充 DAC 半缓冲 */
void fill_dac_half(uint32_t start_index);

#endif /* DAC_PROC_H */

