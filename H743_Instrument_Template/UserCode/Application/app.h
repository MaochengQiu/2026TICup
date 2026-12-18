#ifndef APP_H
#define APP_H

#include <stdbool.h>

/*
 * 初始化应用层。
 *
 * 调用前，CubeMX生成的外设初始化必须已经完成。
 */
bool App_Init(void);

/*
 * 应用主循环。
 *
 * 必须在main()的while(1)中持续调用。
 */
void App_Run(void);

#endif
