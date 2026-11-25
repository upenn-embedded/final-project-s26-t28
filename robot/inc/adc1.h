// adc1.h：ADC1 单次转换（轮询，不用中断），12 位，时钟 = 170 MHz / 4 = 42.5 MHz
//
// 通道：PA0 = ADC1_IN1（电池分压），PA1 = ADC1_IN2（coilgun 电压，以后用）
// 采样时间固定 640.5 个 ADC 时钟（约 15 µs），适合分压电阻这种内阻大的信号源。

#ifndef ADC1_H
#define ADC1_H

#include <stdint.h>

uint8_t Adc1Init(void);                // 上电、校准、使能，成功返回 1
void Adc1EnablePin(uint8_t pa_pin);    // 把 PAx 设成模拟输入
uint16_t Adc1Read(uint8_t channel);    // 转换一次，返回 0..4095；超时返回 0xFFFF

#endif
