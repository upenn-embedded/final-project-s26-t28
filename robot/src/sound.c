// sound.c：DAC + TIM6 + DMA 播放 8 位音频，寄存器直接操作
//
// 数据通路：Flash 音频或 SD 卡上的 WAV →（主循环补数据、乘音量）→ RAM 环形缓冲 →（DMA1 通道 1，TIM6 触发）→ DAC1_DHR8R1 → PA4
// DAC 不用触发（TEN1 = 0）：DMA 一写进 DHR8R1，下一个时钟就输出。
// DMA 请求来源 = TIM6_UP（DMAMUX 请求号 8，RM0440 表 93）。

#include "stm32g4xx.h"
#include "sound.h"

#define BUF_LEN       1024   // 环形缓冲区：两半各 512 个样本，约 46 ms
#define HALF          (BUF_LEN / 2)
#define DMAMUX_TIM6UP 8U
#define PIN_AMP_SD    0U     // PB0
#define SILENCE       128U
#define TIMER_CLK_HZ  170000000UL

static uint8_t buf[BUF_LEN];
static const uint8_t *clip_data;
static uint32_t clip_len;
static uint32_t clip_pos;      // 下一个要放进缓冲区的样本
static SoundReader stream_read; // 不为 0 = 从 SD 卡边读边放（clip_data 不用）
static uint8_t playing;
static uint8_t tail_halves;    // 音频放完后再放几个半缓冲的静音，然后停
static uint16_t volume = 256;
static SoundStats stats;

static void
AmpEnable(uint8_t on)
{
    GPIOB->BSRR = on ? (1UL << PIN_AMP_SD) : (1UL << (PIN_AMP_SD + 16U));
}

// 补一半缓冲区：从音频里取，乘音量；音频放完就补静音
static void
Fill(uint8_t *dst)
{
    uint16_t n = 0;
    if (clip_pos < clip_len) {
        uint32_t left = clip_len - clip_pos;
        uint16_t want = (left < HALF) ? (uint16_t) left : HALF;
        if (stream_read) {
            n = stream_read(dst, want);   // 从 SD 卡读（读失败就提前结束）
            if (n < want) {
                clip_len = clip_pos + n;
            }
        } else {
            for (uint16_t i = 0; i < want; i++) {
                dst[i] = clip_data[clip_pos + i];
            }
            n = want;
        }
        clip_pos += n;
    }
    for (uint16_t i = 0; i < n; i++) {
        int32_t v = ((int32_t) dst[i] - (int32_t) SILENCE) * volume / 256;
        dst[i] = (uint8_t) (v + (int32_t) SILENCE);
    }
    for (uint16_t i = n; i < HALF; i++) {
        dst[i] = SILENCE;
    }
}

void
SoundInit(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_DMA1EN | RCC_AHB1ENR_DMAMUX1EN;
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN | RCC_AHB2ENR_GPIOBEN | RCC_AHB2ENR_DAC1EN;
    RCC->APB1ENR1 |= RCC_APB1ENR1_TIM6EN;
    (void) RCC->APB1ENR1;

    // PB0：功放 SD，推挽输出，先关掉功放
    AmpEnable(0);
    GPIOB->MODER = (GPIOB->MODER & ~(3UL << (2 * PIN_AMP_SD))) | (1UL << (2 * PIN_AMP_SD));
    GPIOB->OTYPER &= ~(1UL << PIN_AMP_SD);

    // PA4：模拟模式（DAC1_OUT1）
    GPIOA->MODER |= 3UL << (2 * 4);
    GPIOA->PUPDR &= ~(3UL << (2 * 4));

    // DAC1 通道 1：AHB 170 MHz > 160 MHz，要设高频接口模式；输出缓冲打开、接外部引脚（MODE1 = 000）
    DAC1->CR = 0;
    DAC1->MCR = (DAC1->MCR & ~(DAC_MCR_HFSEL_Msk | DAC_MCR_MODE1_Msk)) | (2UL << DAC_MCR_HFSEL_Pos);
    DAC1->CR = DAC_CR_EN1;   // 不用触发，写 DHR 就输出
    DAC1->DHR8R1 = SILENCE;  // 先停在中点，开功放时不会“啪”一声

    // TIM6：11025 Hz 更新事件，每次更新发一个 DMA 请求
    TIM6->CR1 = 0;
    TIM6->PSC = 0;
    TIM6->ARR = (uint32_t) (TIMER_CLK_HZ / SOUND_RATE_HZ - 1U);
    TIM6->EGR = TIM_EGR_UG;
    TIM6->SR = 0;

    // DMAMUX 通道 0（对应 DMA1 通道 1）选 TIM6_UP
    DMAMUX1_Channel0->CCR = DMAMUX_TIM6UP;

    // DMA1 通道 1：内存 8 位 → 外设 32 位（DAC 寄存器要按字访问，高位补 0），内存地址自增，循环
    DMA1_Channel1->CCR = 0;
    DMA1_Channel1->CPAR = (uint32_t) &DAC1->DHR8R1;
    DMA1_Channel1->CMAR = (uint32_t) buf;
    DMA1_Channel1->CNDTR = BUF_LEN;
    DMA1_Channel1->CCR = DMA_CCR_DIR | DMA_CCR_CIRC | DMA_CCR_MINC | DMA_CCR_PSIZE_1;

    for (uint16_t i = 0; i < BUF_LEN; i++) {
        buf[i] = SILENCE;
    }
    playing = 0;
}

void
SoundStop(void)
{
    TIM6->CR1 &= ~TIM_CR1_CEN;
    TIM6->DIER &= ~TIM_DIER_UDE;
    DMA1_Channel1->CCR &= ~DMA_CCR_EN;
    DMA1->IFCR = DMA_IFCR_CGIF1;
    DAC1->DHR8R1 = SILENCE;
    AmpEnable(0);
    playing = 0;
}

static uint8_t Start(void);

uint8_t
SoundPlay(const uint8_t *clip, uint32_t len)
{
    if (clip == 0 || len == 0) {
        return 0;
    }
    SoundStop();
    clip_data = clip;
    stream_read = 0;
    clip_len = len;
    return Start();
}

uint8_t
SoundPlayStream(uint32_t len, SoundReader reader)
{
    if (reader == 0 || len == 0) {
        return 0;
    }
    SoundStop();
    clip_data = 0;
    stream_read = reader;
    clip_len = len;
    return Start();
}

static uint8_t
Start(void)
{
    clip_pos = 0;
    tail_halves = 0;
    stats.played = 0;
    stats.late = 0;
    Fill(buf);
    Fill(buf + HALF);

    DMA1_Channel1->CNDTR = BUF_LEN;
    DMA1->IFCR = DMA_IFCR_CGIF1;
    DMA1_Channel1->CCR |= DMA_CCR_EN;
    AmpEnable(1);
    TIM6->CNT = 0;
    TIM6->SR = 0;
    TIM6->DIER |= TIM_DIER_UDE;
    TIM6->CR1 |= TIM_CR1_CEN;
    playing = 1;
    return 1;
}

uint8_t
SoundIsPlaying(void)
{
    return playing;
}

void
SoundSetVolume(uint16_t vol)
{
    volume = (vol > 256) ? 256 : vol;
}

void
SoundGetStats(SoundStats *st)
{
    *st = stats;
}

void
SoundManager(void)
{
    if (!playing) {
        return;
    }
    uint32_t isr = DMA1->ISR;
    if (isr & DMA_ISR_TEIF1) {   // DMA 传输出错：停掉
        SoundStop();
        return;
    }
    uint8_t half = (isr & DMA_ISR_HTIF1) ? 1 : 0;
    uint8_t full = (isr & DMA_ISR_TCIF1) ? 1 : 0;
    if (!half && !full) {
        return;
    }
    if (half && full) {
        stats.late++;   // 两个标志同时在：上一半已经被放了第二遍，补晚了
    }
    if (half) {
        DMA1->IFCR = DMA_IFCR_CHTIF1;
        Fill(buf);   // DMA 正在放后一半，补前一半
    }
    if (full) {
        DMA1->IFCR = DMA_IFCR_CTCIF1;
        Fill(buf + HALF);   // DMA 回到前一半，补后一半
    }
    stats.played += HALF;

    // 音频放完后，再放两个半缓冲（缓冲里剩下的音频 + 一段静音）然后停
    if (clip_pos >= clip_len) {
        if (++tail_halves >= 3) {
            SoundStop();
        }
    }
}
