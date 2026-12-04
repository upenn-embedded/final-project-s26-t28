// sdcard.c：microSD SPI 模式驱动（只读），寄存器直接操作 SPI2
//
// 初始化顺序（SD 物理层规范 SPI 模式）：CS 高时先给 80 个以上时钟 → CMD0 进 SPI 模式 → CMD8 问电压 →
// 反复 ACMD41 直到卡准备好 → CMD58 读 OCR 看是不是 SDHC → 不是 SDHC 的话 CMD16 设块长 512。
// 初始化用最慢的时钟（170 MHz / 256 ≈ 664 kHz），之后读数据用 5.3 MHz（和屏幕一样，杜邦线长，不追求快）。

#include "sdcard.h"
#include "stm32g4xx.h"
#include "sys.h"

#define PIN_CS    15U   // PA15 = SDCS
#define PIN_MISO  14U   // PB14 = SPI2_MISO（AF5）
#define BR_INIT   7U    // 170 MHz / 256
#define BR_FAST   4U    // 170 MHz / 32 = 5.3 MHz
#define TIMEOUT_MS 5U

static uint8_t high_capacity = 0;
static uint8_t inited = 0;
static const char *last_err = "not initialised";
static uint32_t saved_cr1;

static void
Cs(uint8_t high)
{
    GPIOA->BSRR = high ? (1UL << PIN_CS) : (1UL << (PIN_CS + 16U));
}

// 全双工收发一个字节
static uint8_t
Xfer(uint8_t b)
{
    uint32_t t = SysMillis();
    while (!(SPI2->SR & SPI_SR_TXE)) {
        if (SysMillis() - t > TIMEOUT_MS) {
            return 0xFF;
        }
    }
    *(__IO uint8_t *) &SPI2->DR = b;
    while (!(SPI2->SR & SPI_SR_RXNE)) {
        if (SysMillis() - t > TIMEOUT_MS) {
            return 0xFF;
        }
    }
    return *(__IO uint8_t *) &SPI2->DR;
}

// 借用 SPI2：等屏幕发完，切成全双工、换成读卡的时钟
static void
BusAcquire(uint8_t br)
{
    uint32_t t = SysMillis();
    while ((SPI2->SR & SPI_SR_BSY) && SysMillis() - t < TIMEOUT_MS) {
    }
    saved_cr1 = SPI2->CR1;
    SPI2->CR1 = saved_cr1 & ~SPI_CR1_SPE;
    SPI2->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI | (br << SPI_CR1_BR_Pos);
    SPI2->CR1 |= SPI_CR1_SPE;
    while (SPI2->SR & SPI_SR_RXNE) {   // 清掉残留的接收数据
        (void) *(__IO uint8_t *) &SPI2->DR;
    }
}

// 还给屏幕：恢复原来的配置（单线只发送）
static void
BusRelease(void)
{
    Cs(1);
    Xfer(0xFF);   // CS 拉高后再给 8 个时钟，卡才会放开 MISO
    uint32_t t = SysMillis();
    while ((SPI2->SR & SPI_SR_BSY) && SysMillis() - t < TIMEOUT_MS) {
    }
    while (SPI2->SR & SPI_SR_RXNE) {
        (void) *(__IO uint8_t *) &SPI2->DR;
    }
    SPI2->CR1 &= ~SPI_CR1_SPE;
    SPI2->CR1 = saved_cr1 & ~SPI_CR1_SPE;
    SPI2->CR1 = saved_cr1;
}

// 发一条命令，返回 R1（最高位为 1 = 没回应）
static uint8_t
Command(uint8_t cmd, uint32_t arg, uint8_t crc)
{
    Cs(1);
    Xfer(0xFF);
    Cs(0);
    Xfer(0xFF);
    Xfer(0x40 | cmd);
    Xfer((uint8_t) (arg >> 24));
    Xfer((uint8_t) (arg >> 16));
    Xfer((uint8_t) (arg >> 8));
    Xfer((uint8_t) arg);
    Xfer(crc | 1U);
    uint8_t r = 0xFF;
    for (uint8_t i = 0; i < 10 && (r & 0x80); i++) {
        r = Xfer(0xFF);
    }
    return r;
}

static uint8_t
AppCommand(uint8_t cmd, uint32_t arg)
{
    Command(55, 0, 0x65);
    return Command(cmd, arg, 0x77);
}

uint8_t
SdInit(void)
{
    inited = 0;
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN | RCC_AHB2ENR_GPIOBEN;
    RCC->APB1ENR1 |= RCC_APB1ENR1_SPI2EN;   // 一般 FaceLcdInit 已经打开了，这里保险起见
    (void) RCC->APB1ENR1;

    // PA15：SDCS，推挽输出，先拉高（不选中卡）
    Cs(1);
    GPIOA->MODER = (GPIOA->MODER & ~(3UL << (2 * PIN_CS))) | (1UL << (2 * PIN_CS));
    GPIOA->OTYPER &= ~(1UL << PIN_CS);
    GPIOA->PUPDR &= ~(3UL << (2 * PIN_CS));

    // PB14：SPI2_MISO（AF5），上拉
    GPIOB->AFR[1] = (GPIOB->AFR[1] & ~(15UL << (4 * (PIN_MISO - 8)))) | (5UL << (4 * (PIN_MISO - 8)));
    GPIOB->MODER = (GPIOB->MODER & ~(3UL << (2 * PIN_MISO))) | (2UL << (2 * PIN_MISO));
    GPIOB->PUPDR = (GPIOB->PUPDR & ~(3UL << (2 * PIN_MISO))) | (1UL << (2 * PIN_MISO));

    BusAcquire(BR_INIT);
    for (uint8_t i = 0; i < 10; i++) {   // CS 高，80 个时钟，让卡进入可以接收命令的状态
        Xfer(0xFF);
    }

    // 调试：先看 MISO 空闲时的电平（CS 高时卡不驱动 MISO，应该被上拉成高）
    uint8_t miso_idle = (GPIOB->IDR & (1UL << PIN_MISO)) ? 1 : 0;
    uint8_t r = 0xFF;
    uint8_t seen_ff = 0, seen_00 = 0, seen_other = 0;
    for (uint8_t i = 0; i < 20 && r != 0x01; i++) {
        r = Command(0, 0, 0x95);
        if (r == 0xFF) {
            seen_ff = 1;
        } else if (r == 0x00) {
            seen_00 = 1;
        } else if (r != 0x01) {
            seen_other = r;
        }
    }
    if (r != 0x01) {
        // 把卡的回应分类打印出来，帮助判断是哪里的问题
        static char msg[96];
        const char *a = "CMD0 no response: R1 ";
        uint8_t k = 0;
        while (*a) {
            msg[k++] = *a++;
        }
        const char *b = seen_other ? "random (noise / wrong clock?)" : (seen_00 ? "always 0x00 (MISO stuck LOW)" : "always 0xFF (card silent / MISO or SDCS not connected)");
        while (*b) {
            msg[k++] = *b++;
        }
        const char *c = miso_idle ? ", MISO idle HIGH" : ", MISO idle LOW";
        while (*c) {
            msg[k++] = *c++;
        }
        msg[k] = 0;
        (void) seen_ff;
        last_err = msg;
        BusRelease();
        return 0;
    }

    uint8_t v2 = 0;
    r = Command(8, 0x1AA, 0x87);
    if (r == 0x01) {
        uint8_t ocr[4];
        for (uint8_t i = 0; i < 4; i++) {
            ocr[i] = Xfer(0xFF);
        }
        if (ocr[2] != 0x01 || ocr[3] != 0xAA) {
            last_err = "CMD8 voltage check failed";
            BusRelease();
            return 0;
        }
        v2 = 1;
    }

    uint32_t t = SysMillis();
    do {
        r = AppCommand(41, v2 ? 0x40000000UL : 0);
    } while (r != 0x00 && SysMillis() - t < 1500);
    if (r != 0x00) {
        last_err = "ACMD41 timeout (card not ready)";
        BusRelease();
        return 0;
    }

    high_capacity = 0;
    if (v2 && Command(58, 0, 0xFD) == 0x00) {
        uint8_t ocr0 = Xfer(0xFF);
        Xfer(0xFF);
        Xfer(0xFF);
        Xfer(0xFF);
        high_capacity = (ocr0 & 0x40) ? 1 : 0;
    }
    if (!high_capacity && Command(16, 512, 0x15) != 0x00) {
        last_err = "CMD16 set block length failed";
        BusRelease();
        return 0;
    }
    BusRelease();
    inited = 1;
    last_err = "ok";
    return 1;
}

uint8_t
SdReadBlock(uint32_t lba, uint8_t *buf)
{
    if (!inited) {
        last_err = "card not initialised";
        return 0;
    }
    BusAcquire(BR_FAST);
    uint8_t r = Command(17, high_capacity ? lba : lba * 512UL, 0x01);
    if (r != 0x00) {
        last_err = "CMD17 rejected";
        BusRelease();
        return 0;
    }
    uint32_t t = SysMillis();
    uint8_t tok;
    do {
        tok = Xfer(0xFF);
    } while (tok == 0xFF && SysMillis() - t < 100);
    if (tok != 0xFE) {
        last_err = "read data token timeout";
        BusRelease();
        return 0;
    }
    for (uint16_t i = 0; i < 512; i++) {
        buf[i] = Xfer(0xFF);
    }
    Xfer(0xFF);   // CRC，不检查
    Xfer(0xFF);
    BusRelease();
    return 1;
}

uint8_t
SdIsHighCapacity(void)
{
    return high_capacity;
}

const char *
SdLastError(void)
{
    return last_err;
}
