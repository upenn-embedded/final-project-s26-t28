// sys.c：HSI16 -> PLL -> 170 MHz，SysTick 1 ms
// 步骤按 RM0440 6.1.5 / 5.1.5：先开 Range 1 boost、设 Flash 等待周期，
// 切到 PLL 时 AHB 先二分频，等至少 1 µs 再改回不分频。

#include "stm32g4xx.h"
#include "sys.h"

static volatile uint32_t ms_count = 0;

static void
ClockInit(void)
{
    // 1. 打开 PWR 时钟，主稳压器设为 Range 1 boost（>150 MHz 必须）
    RCC->APB1ENR1 |= RCC_APB1ENR1_PWREN;
    (void) RCC->APB1ENR1;
    PWR->CR5 &= ~PWR_CR5_R1MODE;

    // 2. Flash 4 个等待周期（Range 1 boost 下 136~170 MHz），打开预取和缓存
    FLASH->ACR = (FLASH->ACR & ~FLASH_ACR_LATENCY) | FLASH_ACR_LATENCY_4WS | FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN;
    while ((FLASH->ACR & FLASH_ACR_LATENCY) != FLASH_ACR_LATENCY_4WS) {
    }

    // 3. 确认 HSI16 已就绪（复位后默认打开）
    RCC->CR |= RCC_CR_HSION;
    while ((RCC->CR & RCC_CR_HSIRDY) == 0) {
    }

    // 4. PLL：16 MHz / M(4) = 4 MHz，× N(85) = 340 MHz（VCO），/ R(2) = 170 MHz
    RCC->CR &= ~RCC_CR_PLLON;
    while ((RCC->CR & RCC_CR_PLLRDY) != 0) {
    }
    RCC->PLLCFGR = RCC_PLLCFGR_PLLSRC_HSI     // 时钟源 HSI16
                   | (3U << RCC_PLLCFGR_PLLM_Pos)   // M = 3 + 1 = 4
                   | (85U << RCC_PLLCFGR_PLLN_Pos)  // N = 85
                   | RCC_PLLCFGR_PLLREN;            // R 输出使能，R 字段 00 表示 /2
    RCC->CR |= RCC_CR_PLLON;
    while ((RCC->CR & RCC_CR_PLLRDY) == 0) {
    }

    // 5. AHB 先 /2，切换系统时钟到 PLL
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_HPRE) | RCC_CFGR_HPRE_DIV2;
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) {
    }

    // 6. 等待 1 µs 以上（此时 HCLK = 85 MHz，200 次循环远大于 1 µs），再把 AHB 改回 /1
    for (volatile uint32_t i = 0; i < 200; i++) {
    }
    RCC->CFGR &= ~RCC_CFGR_HPRE;

    // APB1、APB2 保持复位默认 /1，所以定时器和串口的时钟都是 170 MHz
}

void
SysInit(void)
{
    // 打开 FPU（CP10、CP11 全权限）。CubeIDE 空工程的启动文件不会做这一步，
    // 不打开的话，任何浮点指令都会进 HardFault
    SCB->CPACR |= (3UL << 20) | (3UL << 22);
    __DSB();
    __ISB();

    ClockInit();
    SysTick_Config(SYS_CLK_HZ / 1000U);   // 1 ms 中断一次
}

uint32_t
SysMillis(void)
{
    return ms_count;   // 32 位读取是原子的
}

// 每 1 ms 在 SysTick 中断里调用一次的钩子，默认什么都不做；coilgun.c 用它给发射计时（不阻塞主循环）
__attribute__((weak)) void
SysTickHook(void)
{
}

// SysTick 中断：计数，然后调用钩子
void
SysTick_Handler(void)
{
    ms_count++;
    SysTickHook();
}
