// debug.h：调试输出，LPUART1（PA2 TX / PA3 RX，AF12），走 ST-LINK 虚拟串口，115200 8N1
// 发送是阻塞的，只用来打印低频的调试信息。

#ifndef DEBUG_H
#define DEBUG_H

#include <stdint.h>

void DebugInit(uint32_t baud);
void DebugPuts(const char *s);
void DebugPutInt(int32_t v);
void DebugPutDeci(int32_t v);   // 打印 0.1 单位的数，例如 -125 -> "-12.5"
void DebugSetMute(uint8_t on);  // 1 = 静音：之后的所有输出都丢掉（学语音时不刷屏），0 = 恢复
uint8_t DebugGetc(uint8_t *c);  // 串口终端里敲了键就返回 1 并取出这个字符，没有返回 0

#endif
