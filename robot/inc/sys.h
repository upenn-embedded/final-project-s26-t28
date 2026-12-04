// sys.h：系统时钟（170 MHz）和 1 ms 节拍
// 模块名用 sys 而不是 system，避免和 CMSIS 启动代码里的 SystemInit() 重名。

#ifndef SYS_H
#define SYS_H

#include <stdint.h>

#define SYS_CLK_HZ  170000000U   // SYSCLK = HCLK = PCLK1 = PCLK2 = 170 MHz

void SysInit(void);
void SysTickHook(void);          // 每 1 ms 在 SysTick 中断里调用（弱定义，模块可以覆盖），里面只能做很短的事              // 时钟切到 170 MHz，启动 SysTick
uint32_t SysMillis(void);        // 上电以来的毫秒数，约 49 天回绕一次，用减法比较时间即可

#endif
