// i2c1.h：I2C1 主机，PB8 SCL / PB9 SDA（AF4），100 kHz，轮询方式
//
// PB8 同时是 BOOT0。模块上的上拉电阻会把它拉高，复位时芯片会进 bootloader，程序不运行。
// 所以用之前要先用 STM32CubeProgrammer 把选项字节 nSWBOOT0 设为 0（只看 nBOOT0 位，不看 PB8 引脚）。

#ifndef I2C1_H
#define I2C1_H

#include <stdint.h>

void I2c1Init(void);
uint8_t I2c1Probe(uint8_t addr);                                        // 1 = 这个地址有设备应答
uint8_t I2c1Write(uint8_t addr, const uint8_t *data, uint8_t len);      // 1 = 成功
uint8_t I2c1Read(uint8_t addr, uint8_t *data, uint8_t len);             // 1 = 成功
uint8_t I2c1WriteReg(uint8_t addr, uint8_t reg, uint8_t value);
uint8_t I2c1ReadReg(uint8_t addr, uint8_t reg, uint8_t *value);         // 写寄存器号，重复起始后读 1 字节（中间不发停止位）

#endif
