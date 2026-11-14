// debug.h：调试输出，LPUART1（PA2 TX / PA3 RX，AF12），走 ST-LINK 虚拟串口，115200 8N1
// 发送是阻塞的，只用来打印低频的调试信息。

#ifndef DEBUG_H
#define DEBUG_H

#include <stdint.h>

void DebugInit(uint32_t baud);
void DebugPuts(const char *s);
void DebugPutInt(int32_t v);
void DebugPutDeci(int32_t v);   // 打印 0.1 单位的数，例如 -125 -> "-12.5"

#endif
