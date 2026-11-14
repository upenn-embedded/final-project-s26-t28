// pwm.h：10 路舵机 PWM 底层驱动
//
// 三个定时器都是 170 MHz 输入，PSC = 169 -> 计数频率 1 MHz（1 个计数 = 1 µs），
// ARR = 19999 -> 周期 20 ms（50 Hz）。CCR 里写多少，高电平就持续多少微秒。
//
//  通道  引脚   定时器     AF    用途
//  0     PA8    TIM1_CH1   AF6   左前 髋
//  1     PA9    TIM1_CH2   AF6   左前 膝
//  2     PA10   TIM1_CH3   AF6   右前 髋
//  3     PA11   TIM1_CH4   AF11  右前 膝
//  4     PC6    TIM3_CH1   AF2   左后 髋
//  5     PC7    TIM3_CH2   AF2   左后 膝
//  6     PC8    TIM3_CH3   AF2   右后 髋
//  7     PC9    TIM3_CH4   AF2   右后 膝
//  8     PA15   TIM2_CH1   AF1   发射器 推送（feed）
//  9     PB10   TIM2_CH3   AF1   发射器 释放（release）
// AF 编号已按 ST 官方 STM32G474R 引脚数据核对。

#ifndef PWM_H
#define PWM_H

#include <stdint.h>

#define PWM_CH_COUNT      10
#define PWM_PERIOD_US     20000U   // 50 Hz

void PwmInit(void);                               // 三个定时器开始计数，引脚先保持低电平（不输出脉冲）
void PwmSetPulse(uint8_t ch, uint16_t pulse_us);  // 设置高电平宽度，下一个周期开始生效
void PwmOutputEnable(uint8_t ch, uint8_t on);     // 1 = 引脚切到定时器输出；0 = 引脚拉低，舵机不受力

#endif
