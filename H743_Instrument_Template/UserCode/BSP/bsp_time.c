#include "bsp_time.h"

#include "tim.h"
#include "stm32h7xx_hal.h"

bool BSP_Time_Init(void)
{
    HAL_StatusTypeDef status;

    /*
     * 从0开始计数。
     */
    __HAL_TIM_SET_COUNTER(&htim5, 0U);

    status = HAL_TIM_Base_Start(&htim5);

    return (status == HAL_OK);
}

uint32_t BSP_Time_GetUs(void)
{
    return (uint32_t)__HAL_TIM_GET_COUNTER(&htim5);
}

uint32_t BSP_Time_ElapsedUs(uint32_t start_us)
{
    /*
     * 无符号整数溢出是定义明确的模 2^32 运算。
     */
    return (uint32_t)(BSP_Time_GetUs() - start_us);
}

bool BSP_Time_IsElapsed(uint32_t start_us,
                        uint32_t delay_us)
{
    return (BSP_Time_ElapsedUs(start_us) >= delay_us);
}

uint32_t BSP_Time_GetMs(void)
{
    return BSP_Time_GetUs() / 1000UL;
}
