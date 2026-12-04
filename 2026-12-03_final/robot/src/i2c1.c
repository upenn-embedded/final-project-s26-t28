// i2c1.c：I2C1 主机驱动（RM0440 第 41 章），轮询，每次传输都有超时，不会卡死主循环

#include "stm32g4xx.h"
#include "sys.h"
#include "i2c1.h"

// 时钟 PCLK1 = 170 MHz，PRESC = 15 -> 10.625 MHz（94 ns 一拍）
// SCLL = 53（5.1 µs），SCLH = 43（4.1 µs），SDADEL = 2，SCLDEL = 4（470 ns）-> 约 95 kHz，满足标准模式时序
#define I2C1_TIMING  ((15UL << 28) | (4UL << 20) | (2UL << 16) | (43UL << 8) | 53UL)
#define I2C_TIMEOUT_MS 5

// 等待某个标志置位；出现 NACK 或超时返回 0
static uint8_t
WaitFlag(uint32_t flag)
{
    uint32_t t0 = SysMillis();
    while ((I2C1->ISR & flag) == 0) {
        if (I2C1->ISR & I2C_ISR_NACKF) {
            return 0;
        }
        if (SysMillis() - t0 > I2C_TIMEOUT_MS) {
            return 0;
        }
    }
    return 1;
}

// 结束一次传输：等停止位，清掉 STOPF、NACKF；出错时复位外设，避免总线卡住
static uint8_t
Finish(uint8_t ok)
{
    uint32_t t0 = SysMillis();
    // 先等停止位，再看有没有 NACK：地址没人应答时，NACKF 要等地址发完才置位，
    // 太早检查会漏掉，扫描时就会把每个地址都当成有设备
    while ((I2C1->ISR & I2C_ISR_STOPF) == 0) {
        if (SysMillis() - t0 > I2C_TIMEOUT_MS) {
            ok = 0;
            break;
        }
    }
    if (I2C1->ISR & I2C_ISR_NACKF) {
        ok = 0;
    }
    I2C1->ICR = I2C_ICR_STOPCF | I2C_ICR_NACKCF;
    if (!ok) {
        I2C1->CR1 &= ~I2C_CR1_PE;   // PE 清零再置位 = 软件复位
        (void) I2C1->CR1;
        I2C1->CR1 |= I2C_CR1_PE;
    }
    return ok;
}

static void
Start(uint8_t addr, uint8_t len, uint8_t read)
{
    I2C1->ICR = I2C_ICR_STOPCF | I2C_ICR_NACKCF;
    I2C1->CR2 = ((uint32_t) addr << 1) | ((uint32_t) len << I2C_CR2_NBYTES_Pos) | I2C_CR2_AUTOEND | (read ? I2C_CR2_RD_WRN : 0) | I2C_CR2_START;
}

void
I2c1Init(void)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOBEN;
    RCC->APB1ENR1 |= RCC_APB1ENR1_I2C1EN;   // 时钟源默认 PCLK1
    (void) RCC->APB1ENR1;

    // PB8、PB9：复用 AF4，开漏，内部上拉（模块上一般还有外部上拉）
    GPIOB->AFR[1] = (GPIOB->AFR[1] & ~((0xFU << 0) | (0xFU << 4))) | (4U << 0) | (4U << 4);
    GPIOB->OTYPER |= (1U << 8) | (1U << 9);
    GPIOB->PUPDR = (GPIOB->PUPDR & ~((3U << 16) | (3U << 18))) | (1U << 16) | (1U << 18);
    GPIOB->OSPEEDR = (GPIOB->OSPEEDR & ~((3U << 16) | (3U << 18))) | (1U << 16) | (1U << 18);
    GPIOB->MODER = (GPIOB->MODER & ~((3U << 16) | (3U << 18))) | (2U << 16) | (2U << 18);

    I2C1->CR1 = 0;
    I2C1->TIMINGR = I2C1_TIMING;
    I2C1->CR1 = I2C_CR1_PE;
}

uint8_t
I2c1Probe(uint8_t addr)
{
    Start(addr, 0, 0);   // 只发地址，不发数据
    return Finish(1);
}

uint8_t
I2c1Write(uint8_t addr, const uint8_t *data, uint8_t len)
{
    Start(addr, len, 0);
    for (uint8_t i = 0; i < len; i++) {
        if (!WaitFlag(I2C_ISR_TXIS)) {
            return Finish(0);
        }
        I2C1->TXDR = data[i];
    }
    return Finish(1);
}

uint8_t
I2c1Read(uint8_t addr, uint8_t *data, uint8_t len)
{
    Start(addr, len, 1);
    for (uint8_t i = 0; i < len; i++) {
        if (!WaitFlag(I2C_ISR_RXNE)) {
            return Finish(0);
        }
        data[i] = (uint8_t) I2C1->RXDR;
    }
    return Finish(1);
}

uint8_t
I2c1WriteReg(uint8_t addr, uint8_t reg, uint8_t value)
{
    uint8_t buf[2] = {reg, value};
    return I2c1Write(addr, buf, 2);
}

// 读寄存器：写寄存器号后不发停止位，直接重复起始（repeated start）再读。
// SEN0539 只认这种方式（DFRobot 库用的是 endTransmission(false)），中间发了停止位的话读回来全是 0。
uint8_t
I2c1ReadReg(uint8_t addr, uint8_t reg, uint8_t *value)
{
    I2C1->ICR = I2C_ICR_STOPCF | I2C_ICR_NACKCF;
    I2C1->CR2 = ((uint32_t) addr << 1) | (1UL << I2C_CR2_NBYTES_Pos) | I2C_CR2_START;   // 不设 AUTOEND
    if (!WaitFlag(I2C_ISR_TXIS)) {
        I2C1->CR2 |= I2C_CR2_STOP;
        return Finish(0);
    }
    I2C1->TXDR = reg;
    if (!WaitFlag(I2C_ISR_TC)) {   // 寄存器号发完，总线保持占用
        I2C1->CR2 |= I2C_CR2_STOP;
        return Finish(0);
    }
    Start(addr, 1, 1);             // 重复起始 + 读 1 字节，读完自动停止
    if (!WaitFlag(I2C_ISR_RXNE)) {
        return Finish(0);
    }
    *value = (uint8_t) I2C1->RXDR;
    return Finish(1);
}
