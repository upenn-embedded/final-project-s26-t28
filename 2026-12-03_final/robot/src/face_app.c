// face_app.c：表情的帧调度。耗时用 DWT 周期计数器测，给串口调试用。

#include "face_app.h"
#include "face_lcd.h"
#include "stm32g4xx.h"

#define FRAME_MS      80
#define CYCLES_PER_US 170   // SysInit 把内核时钟设成 170 MHz

#define BAND_ROWS 16   // 每圈画 16 行：一帧 = 2 屏 × 10 块，每块只占用主循环一小会儿

typedef enum {
    STEP_WAIT = 0,   // 等下一帧的时间
    STEP_RENDER,     // 分块画：左屏 10 块，再右屏 10 块
    STEP_SEND,       // 逐行发送，左右交替
} FaceStep;

static uint16_t framebuffer[2][FACE_W * FACE_H_PIX];   // 81920 字节
static FaceStep step;
static uint32_t frame_t;
static uint32_t frame_now;   // 这一帧的动画时间，左右屏用同一个
static uint16_t row;
static uint8_t side;
static FaceStats stats;

static void
CycleCounterInit(void)
{
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

static void
Track(uint32_t *max_us, uint32_t start_cycles)
{
    uint32_t us = (DWT->CYCCNT - start_cycles) / CYCLES_PER_US;
    if (us > *max_us) {
        *max_us = us;
    }
}

void
FaceAppInit(uint32_t now)
{
    CycleCounterInit();
    FaceInit(now);
    FaceLcdInit(now);
    frame_t = now - FRAME_MS;
    step = STEP_WAIT;
    row = 0;
    side = 0;
}

void
FaceAppSetPose(FacePose pose, uint32_t now)
{
    FaceSetPose(pose, now);
}

int
FaceAppDisplayStatus(void)
{
    return FaceLcdReady();
}

void
FaceAppTakeStats(FaceStats *st)
{
    *st = stats;
    stats.render_max_us = 0;
    stats.row_max_us = 0;
}

void
FaceAppTask(uint32_t now)
{
    FaceLcdPoll(now);
    if (FaceLcdReady() != 1) {
        return;
    }

    uint32_t c0 = DWT->CYCCNT;
    switch (step) {
    case STEP_WAIT:
        if (now - frame_t < FRAME_MS) {
            return;
        }
        frame_t = now;
        frame_now = now;
        row = 0;
        side = 0;
        step = STEP_RENDER;
        break;

    case STEP_RENDER:
        FaceRenderRows(frame_now, side, framebuffer[side], row, (uint16_t) (row + BAND_ROWS));
        Track(&stats.render_max_us, c0);
        row += BAND_ROWS;
        if (row >= FACE_H_PIX) {
            row = 0;
            side ^= 1U;
            if (side == 0) {   // 两块屏都画完了，开始发送
                step = STEP_SEND;
            }
        }
        break;

    case STEP_SEND:
        // 左右屏交替发一行，整屏不一次性阻塞发送
        if (!FaceLcdRow(side, row, framebuffer[side] + row * FACE_W)) {
            step = STEP_WAIT;   // SPI 出错：FaceLcdReady() 变成 -1，之后不再刷新
            return;
        }
        Track(&stats.row_max_us, c0);
        side ^= 1U;
        if (side == 0 && ++row == FACE_H_PIX) {
            stats.frames++;
            step = STEP_WAIT;
        }
        break;
    }
}
