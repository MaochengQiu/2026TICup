#ifndef ADC_PROC_H
#define ADC_PROC_H

#include <stdint.h>
#include "phase_calc.h"

/* ADC 环形缓存
 * 定义在 adc_proc.c
 * phase_calc.c 需要读取它，所以这里必须 extern 声明
 */
extern uint16_t adc_ring[RING_SIZE];

/* ADC 当前写入位置
 * 定义在 adc_proc.c
 * dac_proc.c 后面也会用到
 */
extern volatile uint32_t adc_write_pos;

/* ADC 处理初始化函数 */
void adc_proc_init(void);

#endif /* ADC_PROC_H */

