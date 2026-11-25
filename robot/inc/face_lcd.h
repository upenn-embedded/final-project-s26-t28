// face_lcd.h：两块 ST7735R（1.8" 128×160）屏幕的 SPI2 驱动，寄存器直接操作
//
// 接线（两块屏共用 SCK、MOSI、DC、RST，只有 CS 分开；不接 MISO）：
//   PB13 SCK（AF5）   PB15 MOSI（AF5）   PB14 D/C   PB2 RST
//   PB12 左屏 CS      PB1 右屏 CS        背光、VCC 按模块要求接电源，程序不控制
// SPI2 = 170 MHz / 32 = 5.3 MHz（face_lcd.c 的 SPI_BR），模式 0，单线只发送。

#ifndef FACE_LCD_H
#define FACE_LCD_H

#include <stdint.h>

void FaceLcdInit(uint32_t now);   // 配好 GPIO、SPI2，拉低复位，初始化序列交给 FaceLcdPoll
void FaceLcdPoll(uint32_t now);   // 不阻塞：每次最多发一条初始化命令，命令之间的延时靠时间判断
int FaceLcdReady(void);           // 0 = 初始化中，1 = 初始化完成，-1 = SPI 超时出错

// 接线测试：把 6 根信号线都改成普通输出。which = 0..5 时只把这一根拉高（3.3 V），其余拉低；
// which < 0 时全部拉低。返回这根线的名字。测试完要重新 FaceLcdInit() 才能正常显示。
const char *FaceLcdPinTest(int which);

// 发送一块屏的一行（128 个像素），成功返回 1。屏幕没有读回线，“成功”只代表 SPI 发完了。
int FaceLcdRow(uint8_t side, uint16_t row, const uint16_t *rgb565);

#endif
