// us100.h：US-100 超声测距，UART 模式（模块背面跳线帽插上）
//
// USART3：PC10 TX → US-100 Echo/RX，PC11 RX ← US-100 Trig/TX，9600 8N1。
// 发 0x55，模块回 2 字节距离（高字节在前，单位 mm）。每 100 ms 测一次，不阻塞主循环。

#ifndef US100_H
#define US100_H

#include <stdint.h>

void Us100Init(void);
void Us100Manager(void);              // 主循环里每圈调用
uint16_t Us100DistanceMm(void);       // 最近一次有效距离（mm），没有有效值时为 0
uint8_t Us100Ok(void);                // 1 = 最近一次测量有回复而且在量程内
uint32_t Us100Timeouts(void);         // 开机以来没有回复的次数（接线检查用）

#endif
