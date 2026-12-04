// adc1.c：ADC1 寄存器直接操作（RM0440 第 21 章：退出深度掉电 → 开稳压器 → 校准 → 使能）

#include "stm32g4xx.h"
#include "sys.h"
#include "adc1.h"

// CR 里的这几位只能写 1、由硬件清 0；改 CR 时先把它们清掉，免得误触发
#define CR_RS_BITS (ADC_CR_ADCAL | ADC_CR_JADSTP | ADC_CR_ADSTP | ADC_CR_JADSTART | ADC_CR_ADSTART | ADC_CR_ADDIS | ADC_CR_ADEN)
#define TIMEOUT_MS 5

static uint8_t ready = 0;

static void
CrSet(uint32_t bits)
{
    ADC1->CR = (ADC1->CR & ~CR_RS_BITS) | bits;
}

static uint8_t
WaitCrClear(uint32_t bit)
{
    uint32_t t = SysMillis();
    while (ADC1->CR & bit) {
        if (SysMillis() - t > TIMEOUT_MS) {
            return 0;
        }
    }
    return 1;
}

static uint8_t
WaitIsr(uint32_t bit)
{
    uint32_t t = SysMillis();
    while (!(ADC1->ISR & bit)) {
        if (SysMillis() - t > TIMEOUT_MS) {
            return 0;
        }
    }
    return 1;
}

void
Adc1EnablePin(uint8_t pa_pin)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;
    GPIOA->MODER |= 3UL << (2 * pa_pin);   // 11 = 模拟
    GPIOA->PUPDR &= ~(3UL << (2 * pa_pin));
}

uint8_t
Adc1Init(void)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_ADC12EN;
    (void) RCC->AHB2ENR;

    // ADC 时钟：同步时钟 HCLK / 4 = 42.5 MHz（上限 60 MHz）。只能在 ADC 关着的时候改
    ADC12_COMMON->CCR = (ADC12_COMMON->CCR & ~ADC_CCR_CKMODE_Msk) | (3UL << ADC_CCR_CKMODE_Pos);

    // 退出深度掉电，开内部稳压器，等它稳定（手册要求 20 µs，这里等 2 ms）
    CrSet(0);
    ADC1->CR &= ~(ADC_CR_DEEPPWD | CR_RS_BITS);
    CrSet(ADC_CR_ADVREGEN);
    uint32_t t = SysMillis();
    while (SysMillis() - t < 2) {
    }

    // 单端校准
    ADC1->CR &= ~(ADC_CR_ADCALDIF | CR_RS_BITS);
    CrSet(ADC_CR_ADCAL);
    if (!WaitCrClear(ADC_CR_ADCAL)) {
        return 0;
    }
    for (volatile int i = 0; i < 100; i++) {   // 校准完到使能之间至少隔 4 个 ADC 时钟
    }

    // 12 位右对齐、单次转换；溢出时新数据覆盖旧数据
    ADC1->CFGR |= ADC_CFGR_OVRMOD;
    ADC1->CFGR &= ~(ADC_CFGR_CONT | ADC_CFGR_RES | ADC_CFGR_ALIGN | ADC_CFGR_EXTEN);

    ADC1->ISR = ADC_ISR_ADRDY;
    CrSet(ADC_CR_ADEN);
    if (!WaitIsr(ADC_ISR_ADRDY)) {
        return 0;
    }
    ready = 1;
    return 1;
}

uint16_t
Adc1Read(uint8_t channel)
{
    if (!ready || channel > 18) {
        return 0xFFFF;
    }
    // 采样时间 640.5 个时钟（SMP = 111），通道 0..9 在 SMPR1，10..18 在 SMPR2
    if (channel < 10) {
        ADC1->SMPR1 |= 7UL << (3 * channel);
    } else {
        ADC1->SMPR2 |= 7UL << (3 * (channel - 10));
    }
    ADC1->SQR1 = (uint32_t) channel << ADC_SQR1_SQ1_Pos;   // 规则组只有 1 个转换（L = 0）

    ADC1->ISR = ADC_ISR_EOC | ADC_ISR_EOS | ADC_ISR_OVR;
    CrSet(ADC_CR_ADSTART);
    if (!WaitIsr(ADC_ISR_EOC)) {
        return 0xFFFF;
    }
    return (uint16_t) ADC1->DR;   // 读 DR 会清 EOC
}
