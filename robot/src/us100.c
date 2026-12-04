// us100.c：US-100 串口测距（USART3，轮询，打开 8 字节接收 FIFO，不用中断）

#include "stm32g4xx.h"
#include "sys.h"
#include "us100.h"

#define US100_BAUD       9600U
#define US100_PERIOD_MS  100U    // 每 100 ms 测一次
#define US100_TIMEOUT_MS 60U     // 发出 0x55 后 60 ms 收不到 2 字节就算失败
#define US100_MAX_MM     4500U   // 模块量程约 4.5 m，超出当作无效

static uint8_t waiting = 0;
static uint8_t nbytes = 0;
static uint8_t buf[2];
static uint32_t t_start = 0;
static uint16_t dist_mm = 0;
static uint8_t ok = 0;
static uint32_t timeouts = 0;

void
Us100Init(void)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOCEN;
    RCC->APB1ENR1 |= RCC_APB1ENR1_USART3EN;   // 时钟源默认 PCLK1 = 170 MHz
    (void) RCC->APB1ENR1;

    // PC10 = TX，PC11 = RX，复用功能 AF7
    GPIOC->AFR[1] = (GPIOC->AFR[1] & ~((0xFU << 8) | (0xFU << 12))) | (7U << 8) | (7U << 12);
    GPIOC->MODER = (GPIOC->MODER & ~((3U << 20) | (3U << 22))) | (2U << 20) | (2U << 22);
    GPIOC->PUPDR = (GPIOC->PUPDR & ~(3U << 22)) | (1U << 22);   // RX 上拉：模块没接时线不悬空

    USART3->CR1 = 0;
    USART3->BRR = (SYS_CLK_HZ + US100_BAUD / 2U) / US100_BAUD;   // 17708
    USART3->CR1 = USART_CR1_FIFOEN | USART_CR1_RE | USART_CR1_TE | USART_CR1_UE;
    t_start = SysMillis();
}

void
Us100Manager(void)
{
    uint32_t now = SysMillis();

    if (USART3->ISR & (USART_ISR_ORE | USART_ISR_FE | USART_ISR_NE)) {
        USART3->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF;
    }

    if (!waiting) {
        if (now - t_start < US100_PERIOD_MS) {
            return;
        }
        while (USART3->ISR & USART_ISR_RXNE_RXFNE) {   // 丢掉上一次多余的字节
            (void) USART3->RDR;
        }
        if (USART3->ISR & USART_ISR_TXE_TXFNF) {
            USART3->TDR = 0x55;   // 触发一次测距
            waiting = 1;
            nbytes = 0;
            t_start = now;
        }
        return;
    }

    while (nbytes < 2 && (USART3->ISR & USART_ISR_RXNE_RXFNE)) {
        buf[nbytes++] = (uint8_t) USART3->RDR;
    }
    if (nbytes == 2) {
        uint16_t d = (uint16_t) (((uint16_t) buf[0] << 8) | buf[1]);
        ok = (d > 0 && d <= US100_MAX_MM);
        if (ok) {
            dist_mm = d;
        }
        waiting = 0;
    } else if (now - t_start >= US100_TIMEOUT_MS) {
        ok = 0;
        timeouts++;
        waiting = 0;
    }
}

uint16_t
Us100DistanceMm(void)
{
    return ok ? dist_mm : 0;
}

uint8_t
Us100Ok(void)
{
    return ok;
}

uint32_t
Us100Timeouts(void)
{
    return timeouts;
}
