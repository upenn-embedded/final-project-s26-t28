// usart1.c：USART1 接收中断 + 256 字节环形缓冲区
// 中断里只把字节放进缓冲区、置标志，解析放在主循环（radio.c）。

#include "stm32g4xx.h"
#include "sys.h"
#include "usart1.h"

#define RX_BUF_SIZE 256   // 必须是 256：下标用 uint8_t，自然回绕

static volatile uint8_t rx_buf[RX_BUF_SIZE];
static volatile uint8_t rx_head = 0;   // 中断写
static volatile uint8_t rx_tail = 0;   // 主循环读
static volatile uint8_t flag_overflow = 0;

void
Usart1Init(uint32_t baud)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOCEN;
    RCC->APB2ENR |= RCC_APB2ENR_USART1EN;   // 时钟源默认 PCLK2 = 170 MHz
    (void) RCC->APB2ENR;

    // PC4 = TX，PC5 = RX，复用功能 AF7
    GPIOC->AFR[0] = (GPIOC->AFR[0] & ~((0xFU << 16) | (0xFU << 20))) | (7U << 16) | (7U << 20);
    GPIOC->MODER = (GPIOC->MODER & ~((3U << 8) | (3U << 10))) | (2U << 8) | (2U << 10);
    GPIOC->PUPDR = (GPIOC->PUPDR & ~(3U << 10)) | (1U << 10);   // RX 上拉：ESP32 没接时线不悬空

    USART1->CR1 = 0;
    USART1->BRR = (SYS_CLK_HZ + baud / 2U) / baud;   // 16 倍过采样，115200 时 BRR = 1476，误差 0.03%
    USART1->CR1 = USART_CR1_RE | USART_CR1_TE | USART_CR1_RXNEIE_RXFNEIE | USART_CR1_UE;

    NVIC_SetPriority(USART1_IRQn, 2);
    NVIC_EnableIRQ(USART1_IRQn);
}

uint8_t
Usart1ReadByte(uint8_t *b)
{
    if (rx_tail == rx_head) {
        return 0;
    }
    *b = rx_buf[rx_tail];
    rx_tail = (uint8_t) (rx_tail + 1U);
    return 1;
}

uint8_t
Usart1TakeOverflow(void)
{
    if (flag_overflow) {
        flag_overflow = 0;
        return 1;
    }
    return 0;
}

void
USART1_IRQHandler(void)
{
    uint32_t isr = USART1->ISR;

    // 错误标志必须清掉，否则 ORE 会让中断一直进来
    if (isr & (USART_ISR_ORE | USART_ISR_FE | USART_ISR_NE | USART_ISR_PE)) {
        USART1->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF | USART_ICR_PECF;
        if (isr & USART_ISR_ORE) {
            flag_overflow = 1;
        }
    }

    if (isr & USART_ISR_RXNE_RXFNE) {
        uint8_t b = (uint8_t) USART1->RDR;   // 读 RDR 同时清 RXNE
        uint8_t next = (uint8_t) (rx_head + 1U);
        if (next != rx_tail) {
            rx_buf[rx_head] = b;
            rx_head = next;
        } else {
            flag_overflow = 1;   // 主循环太久没读，缓冲区满了
        }
    }
}
