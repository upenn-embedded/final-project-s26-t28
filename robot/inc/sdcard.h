// sdcard.h：microSD 卡（SPI 模式），装在右眼那块 Adafruit 1.8" TFT 的卡槽里
//
// 和两块屏共用 SPI2：SCK PB13、MOSI PB15 是共用的；MISO 接 PB14（AF5），卡的片选 SDCS 接 PA15。
// 屏幕的 DC 因此从 PB14 挪到了 PB10。
// 屏幕平时把 SPI2 设成单线只发送；读卡时临时切成全双工、读完再切回去，主循环是一件一件按顺序做的，不会和屏幕抢总线。
// 只读：不写卡，卡上原来的文件不会被改动。

#ifndef SDCARD_H
#define SDCARD_H

#include <stdint.h>

uint8_t SdInit(void);                                // 1 = 卡初始化成功（要在 FaceLcdInit 之后调用，SPI2 已打开）
uint8_t SdReadBlock(uint32_t lba, uint8_t *buf);     // 读一个 512 字节扇区，1 = 成功
uint8_t SdIsHighCapacity(void);                      // 1 = SDHC / SDXC（按块寻址）
const char *SdLastError(void);                       // 最近一次失败的原因（调试打印用）

#endif
