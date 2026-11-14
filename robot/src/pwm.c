// pwm.c：TIM1 / TIM3 / TIM2 产生 50 Hz 舵机 PWM

#include "stm32g4xx.h"
#include "sys.h"
#include "pwm.h"

#define PWM_TICK_HZ   1000000U   // 计数频率 1 MHz

typedef struct {
    TIM_TypeDef *tim;
    uint8_t ch;            // 定时器通道 1..4
    GPIO_TypeDef *port;
    uint8_t pin;
    uint8_t af;
} PwmChannel;

static const PwmChannel pwm_ch[PWM_CH_COUNT] = {
    {TIM1, 1, GPIOA, 8, 6},  {TIM1, 2, GPIOA, 9, 6}, {TIM1, 3, GPIOA, 10, 6}, {TIM1, 4, GPIOA, 11, 11},
    {TIM3, 1, GPIOC, 6, 2},  {TIM3, 2, GPIOC, 7, 2}, {TIM3, 3, GPIOC, 8, 2},  {TIM3, 4, GPIOC, 9, 2},
    {TIM2, 1, GPIOA, 15, 1}, {TIM2, 3, GPIOB, 10, 1},
};

// 引脚设成普通输出并输出低电平：舵机收不到脉冲就不出力
static void
PinLow(const PwmChannel *c)
{
    c->port->BSRR = 1U << (c->pin + 16);
    c->port->MODER = (c->port->MODER & ~(3U << (c->pin * 2))) | (1U << (c->pin * 2));
}

// 引脚交给定时器
static void
PinAf(const PwmChannel *c)
{
    c->port->MODER = (c->port->MODER & ~(3U << (c->pin * 2))) | (2U << (c->pin * 2));
}

static void
PinSetup(const PwmChannel *c)
{
    volatile uint32_t *afr = &c->port->AFR[c->pin >> 3];
    uint32_t shift = (c->pin & 7U) * 4U;
    *afr = (*afr & ~(0xFU << shift)) | ((uint32_t) c->af << shift);
    c->port->OTYPER &= ~(1U << c->pin);                  // 推挽
    c->port->OSPEEDR &= ~(3U << (c->pin * 2));           // 低速就够，边沿慢一点干扰小
    c->port->PUPDR &= ~(3U << (c->pin * 2));             // 不上下拉（PA15 复位后默认上拉，这里去掉）
    PinLow(c);
}

// 通道设为 PWM 模式 1（计数值 < CCR 时输出高），打开 CCR 预装载
static void
ChannelSetup(const PwmChannel *c)
{
    uint32_t mode = (6U << 4) | (1U << 3);   // OCxM = 0110，OCxPE = 1
    if (c->ch <= 2) {
        uint32_t shift = (c->ch == 1) ? 0U : 8U;
        c->tim->CCMR1 = (c->tim->CCMR1 & ~(0x1007FU << shift)) | (mode << shift);
    } else {
        uint32_t shift = (c->ch == 3) ? 0U : 8U;
        c->tim->CCMR2 = (c->tim->CCMR2 & ~(0x1007FU << shift)) | (mode << shift);
    }
    c->tim->CCER |= 1U << ((c->ch - 1U) * 4U);   // CCxE = 1，高电平有效
}

static void
TimerSetup(TIM_TypeDef *tim)
{
    tim->CR1 = 0;
    tim->PSC = SYS_CLK_HZ / PWM_TICK_HZ - 1U;   // 169
    tim->ARR = PWM_PERIOD_US - 1U;              // 19999
    tim->CR1 |= TIM_CR1_ARPE;
}

static void
TimerStart(TIM_TypeDef *tim)
{
    tim->EGR = TIM_EGR_UG;      // 把 PSC、ARR、CCR 的预装载值写进影子寄存器
    tim->CR1 |= TIM_CR1_CEN;
}

void
PwmInit(void)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN | RCC_AHB2ENR_GPIOBEN | RCC_AHB2ENR_GPIOCEN;
    RCC->APB2ENR |= RCC_APB2ENR_TIM1EN;
    RCC->APB1ENR1 |= RCC_APB1ENR1_TIM2EN | RCC_APB1ENR1_TIM3EN;
    (void) RCC->APB1ENR1;

    TimerSetup(TIM1);
    TimerSetup(TIM2);
    TimerSetup(TIM3);

    for (uint8_t i = 0; i < PWM_CH_COUNT; i++) {
        PinSetup(&pwm_ch[i]);
        ChannelSetup(&pwm_ch[i]);
        PwmSetPulse(i, 1500);   // 默认中位，真正的初始角度由 servo 模块写入
    }

    TIM1->BDTR |= TIM_BDTR_MOE;   // TIM1 是高级定时器，必须打开主输出，否则引脚没有波形

    TimerStart(TIM1);
    TimerStart(TIM2);
    TimerStart(TIM3);
}

void
PwmSetPulse(uint8_t ch, uint16_t pulse_us)
{
    if (ch >= PWM_CH_COUNT) {
        return;
    }
    if (pulse_us > PWM_PERIOD_US - 1U) {
        pulse_us = PWM_PERIOD_US - 1U;
    }
    const PwmChannel *c = &pwm_ch[ch];
    switch (c->ch) {
    case 1:
        c->tim->CCR1 = pulse_us;
        break;
    case 2:
        c->tim->CCR2 = pulse_us;
        break;
    case 3:
        c->tim->CCR3 = pulse_us;
        break;
    default:
        c->tim->CCR4 = pulse_us;
        break;
    }
}

void
PwmOutputEnable(uint8_t ch, uint8_t on)
{
    if (ch >= PWM_CH_COUNT) {
        return;
    }
    if (on) {
        PinAf(&pwm_ch[ch]);
    } else {
        PinLow(&pwm_ch[ch]);
    }
}
