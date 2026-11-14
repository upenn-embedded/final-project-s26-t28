// launcher.c：发射动作序列
// 一次发射：释放舵机打开卡扣 -> 弹簧推出最下面一片 -> 卡扣复位 -> 推送舵机重新压簧/补片 -> 回到待机
// 序列一旦开始就会走完，保证机构最后停在“卡住”的安全状态；断线只影响能不能开始下一次。
//
// 下面的角度和时间都是占位值，等发射器机构做出来以后按实物调整。

#include "sys.h"
#include "servo.h"
#include "launcher.h"

#define RELEASE_LOCK_D     0      // 释放舵机：卡住（0.1°）
#define RELEASE_OPEN_D     450    // 释放舵机：打开
#define FEED_REST_D        0      // 推送舵机：待机
#define FEED_COCK_D        700    // 推送舵机：压簧 / 补片

typedef struct {
    uint8_t servo;
    int16_t angle_d;
    uint16_t move_ms;   // 转过去用多久
    uint16_t hold_ms;   // 到位后再等多久
} LaunchStep;

static const LaunchStep steps[] = {
    {SERVO_RELEASE, RELEASE_OPEN_D, 150, 250},   // 打开卡扣，飞盘射出
    {SERVO_RELEASE, RELEASE_LOCK_D, 200, 100},   // 卡扣复位
    {SERVO_FEED, FEED_COCK_D, 400, 150},         // 压簧，下一片落到位
    {SERVO_FEED, FEED_REST_D, 400, 100},         // 回到待机
};
#define STEP_COUNT (sizeof(steps) / sizeof(steps[0]))

static uint8_t armed = 0;
static uint8_t step = STEP_COUNT;   // = STEP_COUNT 表示空闲
static uint32_t step_t0 = 0;

static void
StartStep(uint8_t i)
{
    step = i;
    step_t0 = SysMillis();
    ServoMoveTo(steps[i].servo, steps[i].angle_d, steps[i].move_ms);
}

void
LauncherInit(void)
{
    armed = 0;
    step = STEP_COUNT;
    ServoMoveTo(SERVO_RELEASE, RELEASE_LOCK_D, 0);
    ServoMoveTo(SERVO_FEED, FEED_REST_D, 0);
}

void
LauncherSetArmed(uint8_t a)
{
    armed = a ? 1 : 0;
}

uint8_t
LauncherIsArmed(void)
{
    return armed;
}

uint8_t
LauncherIsBusy(void)
{
    return step < STEP_COUNT;
}

uint8_t
LauncherFire(void)
{
    if (!armed || LauncherIsBusy()) {
        return 0;
    }
    StartStep(0);
    return 1;
}

void
LauncherManager(void)
{
    if (step >= STEP_COUNT) {
        return;
    }
    const LaunchStep *s = &steps[step];
    if (SysMillis() - step_t0 >= (uint32_t) s->move_ms + s->hold_ms) {
        if (step + 1U < STEP_COUNT) {
            StartStep((uint8_t) (step + 1U));
        } else {
            step = STEP_COUNT;
        }
    }
}
