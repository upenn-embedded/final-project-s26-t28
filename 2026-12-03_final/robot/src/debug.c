// debug.c：LPUART1 阻塞发送

#include "stm32g4xx.h"
#include "sys.h"
#include "debug.h"

void
DebugInit(uint32_t baud)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN;
    RCC->APB1ENR2 |= RCC_APB1ENR2_LPUART1EN;   // 时钟源默认 PCLK1 = 170 MHz
    (void) RCC->APB1ENR2;

    // PA2 = TX，PA3 = RX，AF12
    GPIOA->AFR[0] = (GPIOA->AFR[0] & ~((0xFU << 8) | (0xFU << 12))) | (12U << 8) | (12U << 12);
    GPIOA->MODER = (GPIOA->MODER & ~((3U << 4) | (3U << 6))) | (2U << 4) | (2U << 6);

    LPUART1->CR1 = 0;
    // LPUART 的 BRR = 256 × f / baud，115200 时为 377778（在 0x300 ~ 0xFFFFF 之间）
    LPUART1->BRR = (uint32_t) (((uint64_t) SYS_CLK_HZ * 256U + baud / 2U) / baud);
    LPUART1->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;
}

static uint8_t mute = 0;

void
DebugSetMute(uint8_t on)
{
    mute = on;
}

uint8_t
DebugGetc(uint8_t *c)
{
    if (LPUART1->ISR & USART_ISR_ORE) {
        LPUART1->ICR = USART_ICR_ORECF;   // 溢出了就清掉，不然收不到新字节
    }
    if (!(LPUART1->ISR & USART_ISR_RXNE_RXFNE)) {
        return 0;
    }
    *c = (uint8_t) LPUART1->RDR;
    return 1;
}

static void
PutChar(char c)
{
    if (mute) {
        return;
    }
    while ((LPUART1->ISR & USART_ISR_TXE_TXFNF) == 0) {
    }
    LPUART1->TDR = (uint8_t) c;
}

void
DebugPuts(const char *s)
{
    while (*s) {
        if (*s == '\n') {
            PutChar('\r');
        }
        PutChar(*s++);
    }
}

void
DebugPutInt(int32_t v)
{
    char buf[12];
    int i = 0;
    uint32_t u;
    if (v < 0) {
        PutChar('-');
        u = (uint32_t) (-(v + 1)) + 1U;
    } else {
        u = (uint32_t) v;
    }
    do {
        buf[i++] = (char) ('0' + u % 10U);
        u /= 10U;
    } while (u != 0);
    while (i > 0) {
        PutChar(buf[--i]);
    }
}

void
DebugPutDeci(int32_t v)
{
    if (v < 0) {
        PutChar('-');
        v = -v;
    }
    DebugPutInt(v / 10);
    PutChar('.');
    PutChar((char) ('0' + v % 10));
}
