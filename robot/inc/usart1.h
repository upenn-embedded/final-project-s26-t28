// usart1.h：和 ESP32 通信的串口（PC4 TX / PC5 RX，AF7），接收用中断 + 环形缓冲区

#ifndef USART1_H
#define USART1_H

#include <stdint.h>

void Usart1Init(uint32_t baud);
uint8_t Usart1ReadByte(uint8_t *b);   // 有数据返回 1 并取出一个字节，没有返回 0
uint8_t Usart1TakeOverflow(void);     // 发生过溢出（硬件 ORE 或缓冲区满）返回 1 并清除

#endif
