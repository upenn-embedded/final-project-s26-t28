// face_lcd.c：ST7735R 初始化和逐行发送。初始化表改编自 Lab4 的 ST7735.c（J. Ye，2021-04-19）。
//
// 颜色或方向不对时调 LCD_MADCTL；画面有偏移时调 LCD_X_OFFSET / LCD_Y_OFFSET。

#include "face_lcd.h"
#include "stm32g4xx.h"
#include "sys.h"

#define PIN_DC       10U   // PB10（原来是 PB14，PB14 让给 SD 卡的 MISO）
#define PIN_RST      2U
#define PIN_CS_LEFT  12U
#define PIN_CS_RIGHT 1U

// 1 = 左右屏对调（实际装上去后发现两只眼睛反了，就改这里，不用改线）
#define FACE_SWAP_SIDES 1
#define PIN_SCK      13U
#define PIN_MOSI     15U

#define LCD_MADCTL     0xC0   // 竖屏、RGB 顺序
#define LCD_X_OFFSET   0
#define LCD_Y_OFFSET   0
#define SPI_TIMEOUT_MS 2
// SPI 分频：3 = /16 = 10.6 MHz，4 = /32 = 5.3 MHz，5 = /64 = 2.7 MHz。
// 杜邦线长、一路时钟分给两块屏时，高速容易出错，先用 5.3 MHz，屏幕正常后再试 3
#define SPI_BR 4U

typedef struct {
    uint8_t cmd;
    uint8_t n;        // 参数个数
    uint16_t delay;   // 发完后等待的毫秒数
    uint8_t data[16];
} LcdCommand;

static const LcdCommand init_cmds[] = {
    {0x01, 0, 150, {0}},                // 软件复位
    {0x11, 0, 500, {0}},                // 退出睡眠
    {0xB1, 3, 0, {0x01, 0x2C, 0x2D}},   // 帧率
    {0xB2, 3, 0, {0x01, 0x2C, 0x2D}},
    {0xB3, 6, 0, {0x01, 0x2C, 0x2D, 0x01, 0x2C, 0x2D}},
    {0xB4, 1, 0, {0x07}},               // 不反转
    {0xC0, 3, 5, {0x0A, 0x02, 0x84}},   // 电源
    {0xC1, 1, 5, {0xC5}},
    {0xC2, 2, 5, {0x0A, 0x00}},
    {0xC3, 2, 5, {0x8A, 0x2A}},
    {0xC4, 2, 5, {0x8A, 0xEE}},
    {0xC5, 1, 0, {0x0E}},         // VCOM
    {0x20, 0, 0, {0}},            // 关闭反色
    {0x36, 1, 0, {LCD_MADCTL}},   // 方向
    {0x3A, 1, 0, {0x05}},         // 16 位色
    {0xE0, 16, 0, {0x02, 0x1C, 0x07, 0x12, 0x37, 0x32, 0x29, 0x2D, 0x29, 0x25, 0x2B, 0x39, 0x00, 0x01, 0x03, 0x10}},
    {0xE1, 16, 0, {0x03, 0x1D, 0x07, 0x06, 0x2E, 0x2C, 0x29, 0x2D, 0x2E, 0x2E, 0x37, 0x3F, 0x00, 0x00, 0x02, 0x10}},
    {0x13, 0, 10, {0}},    // 正常显示
    {0x29, 0, 100, {0}},   // 开显示
};

#define INIT_COUNT (sizeof(init_cmds) / sizeof(init_cmds[0]))

static uint8_t stage;   // 0 = 复位脚拉低中，1 = 发初始化命令
static uint8_t cmd_index;
static uint32_t stage_t;
static uint32_t wait_ms;
static int8_t ready;
static int8_t failed;

static void
Pin(uint8_t p, uint8_t high)
{
    GPIOB->BSRR = high ? (1UL << p) : (1UL << (p + 16U));
}

// 等 SR 里的某一位变成 set，超时返回 0
static uint8_t
Wait(uint32_t mask, uint8_t set)
{
    uint32_t start = SysMillis();
    while (((SPI2->SR & mask) != 0) != set) {
        if (SysMillis() - start >= SPI_TIMEOUT_MS) {
            return 0;
        }
    }
    return 1;
}

static uint8_t
Byte(uint8_t b)
{
    if (!Wait(SPI_SR_TXE, 1)) {
        return 0;
    }
    *(__IO uint8_t *) &SPI2->DR = b;   // 8 位写，FIFO 里只放一个字节
    return 1;
}

// 等最后一个字节发完，再拉高两个 CS
static uint8_t
End(void)
{
    uint8_t ok = Wait(SPI_SR_TXE, 1) && Wait(SPI_SR_BSY, 0);
    Pin(PIN_CS_LEFT, 1);
    Pin(PIN_CS_RIGHT, 1);
    return ok;
}

// 选中一块屏，发命令字节（DC = 0），再发参数（DC = 1）
static uint8_t
Begin(uint8_t side, uint8_t cmd)
{
    Pin((side ^ FACE_SWAP_SIDES) ? PIN_CS_RIGHT : PIN_CS_LEFT, 0);
    Pin(PIN_DC, 0);
    if (!Byte(cmd) || !Wait(SPI_SR_BSY, 0)) {   // 命令字节真正发完才能切 DC
        return 0;
    }
    Pin(PIN_DC, 1);
    return 1;
}

static uint8_t
Cmd(uint8_t side, uint8_t cmd, const uint8_t *data, uint8_t len)
{
    if (!Begin(side, cmd)) {
        End();
        return 0;
    }
    for (uint8_t i = 0; i < len; i++) {
        if (!Byte(data[i])) {
            End();
            return 0;
        }
    }
    return End();
}

void
FaceLcdInit(uint32_t now)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOBEN;
    RCC->APB1ENR1 |= RCC_APB1ENR1_SPI2EN;
    (void) RCC->APB1ENR1;

    // CS、DC、RST：推挽输出，先输出高
    const uint8_t outs[] = {PIN_CS_LEFT, PIN_CS_RIGHT, PIN_DC, PIN_RST};
    for (uint8_t i = 0; i < sizeof outs; i++) {
        uint8_t p = outs[i];
        Pin(p, 1);
        GPIOB->MODER = (GPIOB->MODER & ~(3UL << (2 * p))) | (1UL << (2 * p));
        GPIOB->OTYPER &= ~(1UL << p);
        GPIOB->PUPDR &= ~(3UL << (2 * p));
    }

    // SCK、MOSI：AF5（SPI2），高速
    const uint8_t afs[] = {PIN_SCK, PIN_MOSI};
    for (uint8_t i = 0; i < sizeof afs; i++) {
        uint8_t p = afs[i];
        GPIOB->AFR[1] = (GPIOB->AFR[1] & ~(15UL << (4 * (p - 8)))) | (5UL << (4 * (p - 8)));
        GPIOB->MODER = (GPIOB->MODER & ~(3UL << (2 * p))) | (2UL << (2 * p));
        GPIOB->OSPEEDR |= 3UL << (2 * p);
        GPIOB->OTYPER &= ~(1UL << p);
        GPIOB->PUPDR &= ~(3UL << (2 * p));
    }

    RCC->APB1RSTR1 |= RCC_APB1RSTR1_SPI2RST;
    RCC->APB1RSTR1 &= ~RCC_APB1RSTR1_SPI2RST;
    SPI2->CR2 = (7U << SPI_CR2_DS_Pos) | SPI_CR2_FRXTH;   // 8 位数据
    // 主机，软件 NSS，单线双向模式里固定为发送，模式 0，时钟 = 170 MHz / 2^(SPI_BR+1)
    SPI2->CR1 = SPI_CR1_MSTR | SPI_CR1_SSM | SPI_CR1_SSI | SPI_CR1_BIDIMODE | SPI_CR1_BIDIOE | (SPI_BR << SPI_CR1_BR_Pos);
    SPI2->CR1 |= SPI_CR1_SPE;

    Pin(PIN_RST, 0);   // 硬件复位，20 ms 后在 FaceLcdPoll 里放开
    stage = 0;
    stage_t = now;
    wait_ms = 20;
    cmd_index = 0;
    ready = 0;
    failed = 0;
}

void
FaceLcdPoll(uint32_t now)
{
    if (ready || failed || now - stage_t < wait_ms) {
        return;
    }
    stage_t = now;
    if (stage == 0) {
        Pin(PIN_RST, 1);
        stage = 1;
        wait_ms = 120;
        return;
    }
    if (cmd_index == INIT_COUNT) {
        ready = 1;
        return;
    }
    const LcdCommand *c = &init_cmds[cmd_index++];
    if (!Cmd(0, c->cmd, c->data, c->n) || !Cmd(1, c->cmd, c->data, c->n)) {
        failed = 1;
        return;
    }
    wait_ms = c->delay;
}

int
FaceLcdReady(void)
{
    return failed ? -1 : ready;
}

int
FaceLcdRow(uint8_t side, uint16_t row, const uint16_t *pixels)
{
    if (ready != 1 || failed || side > 1 || row >= 160) {
        return 0;
    }
    uint16_t y = row + LCD_Y_OFFSET;
    const uint8_t col[] = {0, LCD_X_OFFSET, 0, 127 + LCD_X_OFFSET};                              // 列 0..127
    const uint8_t rows[] = {(uint8_t) (y >> 8), (uint8_t) y, (uint8_t) (y >> 8), (uint8_t) y};   // 只有这一行
    if (!Cmd(side, 0x2A, col, 4) || !Cmd(side, 0x2B, rows, 4) || !Begin(side, 0x2C)) {
        End();
        failed = 1;
        return 0;
    }
    for (uint8_t i = 0; i < 128; i++) {
        if (!Byte((uint8_t) (pixels[i] >> 8)) || !Byte((uint8_t) pixels[i])) {
            End();
            failed = 1;
            return 0;
        }
    }
    if (!End()) {
        failed = 1;
        return 0;
    }
    return 1;
}

const char *
FaceLcdPinTest(int which)
{
    static const uint8_t pins[6] = {PIN_SCK, PIN_MOSI, PIN_DC, PIN_RST, PIN_CS_LEFT, PIN_CS_RIGHT};
    static const char *const names[6] = {"SCK PB13 (CN10-30)", "SDA/MOSI PB15 (CN10-26)", "DC PB10 (CN10-25)", "RST PB2 (CN10-22)", "CS left PB12 (CN10-16)", "CS right PB1 (CN10-24)"};
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOBEN;
    SPI2->CR1 &= ~SPI_CR1_SPE;
    for (uint8_t i = 0; i < 6; i++) {
        uint8_t p = pins[i];
        Pin(p, (int) i == which);
        GPIOB->MODER = (GPIOB->MODER & ~(3UL << (2 * p))) | (1UL << (2 * p));   // 普通输出
    }
    ready = 0;
    return (which >= 0 && which < 6) ? names[which] : "all low";
}
