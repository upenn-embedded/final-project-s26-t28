// servo.c：角度 -> 脉宽，限位，S 形平滑插值，逐个上电

#include "sys.h"
#include "pwm.h"
#include "servo.h"

// SG92R：500 µs ~ 2500 µs 大约对应 0° ~ 180°，即 2000 µs / 1800（0.1°）= 10/9 µs 每 0.1°
#define US_PER_DECI_NUM   10
#define US_PER_DECI_DEN   9
#define STAGGER_MS        80

typedef struct {
    uint16_t center_us;   // 站立姿态时的脉宽（标定得到）
    int8_t dir;           // +1 或 -1
    uint16_t min_us;      // 机械限位，防止关节撞到机身
    uint16_t max_us;
} ServoCal;

// ======== 标定表：组装后用标定模式测出来再改 ========
// 现在是默认值：中位 1500 µs，左侧 +1、右侧 -1，限位 600~2400 µs。
static const ServoCal servo_cal[SERVO_COUNT] = {
    {1500, +1, 600, 2400},   // FL_HIP
    {1500, +1, 600, 2400},   // FL_KNEE
    {1500, -1, 600, 2400},   // FR_HIP
    {1500, -1, 600, 2400},   // FR_KNEE
    {1500, +1, 600, 2400},   // RL_HIP
    {1500, +1, 600, 2400},   // RL_KNEE
    {1500, -1, 600, 2400},   // RR_HIP
    {1500, -1, 600, 2400},   // RR_KNEE
    {1500, +1, 600, 2400},   // FEED
    {1500, +1, 600, 2400},   // RELEASE
};

static const char *const servo_name[SERVO_COUNT] = {
    "FL_HIP", "FL_KNEE", "FR_HIP", "FR_KNEE", "RL_HIP", "RL_KNEE", "RR_HIP", "RR_KNEE", "FEED", "RELEASE",
};

typedef struct {
    int16_t start_d;     // 本次运动的起点
    int16_t target_d;    // 终点
    int16_t now_d;       // 当前角度
    uint32_t t0;         // 起始时刻（ms）
    uint16_t dur;        // 运动时长（ms）
    uint16_t pulse;      // 当前脉宽
    uint8_t busy;
    uint8_t raw;         // 1 = 标定模式，脉宽由 ServoSetRawUs 直接给
    uint8_t enabled;
} ServoState;

static ServoState sv[SERVO_COUNT];
static uint8_t stagger_next = SERVO_COUNT;   // 下一个要打开的舵机，= SERVO_COUNT 表示没有在逐个上电
static uint32_t stagger_t = 0;
static uint32_t update_t = 0;

static uint16_t
AngleToPulse(uint8_t id, int16_t angle_d)
{
    const ServoCal *c = &servo_cal[id];
    int32_t us = (int32_t) c->center_us + (int32_t) c->dir * angle_d * US_PER_DECI_NUM / US_PER_DECI_DEN;
    if (us < c->min_us) {
        us = c->min_us;
    }
    if (us > c->max_us) {
        us = c->max_us;
    }
    return (uint16_t) us;
}

static int16_t
PulseToAngle(uint8_t id, uint16_t us)
{
    const ServoCal *c = &servo_cal[id];
    int32_t d = ((int32_t) us - c->center_us) * US_PER_DECI_DEN / US_PER_DECI_NUM;
    return (int16_t) (d * c->dir);
}

// S 形插值（smoothstep）：起步和停下时速度为 0，避免腿部抖动
// p 是 0..1024 的进度，返回 0..1024
static uint32_t
Smooth(uint32_t p)
{
    return (p * p * (3U * 1024U - 2U * p)) >> 20;
}

static void
Apply(uint8_t id)
{
    uint16_t us = AngleToPulse(id, sv[id].now_d);
    if (us != sv[id].pulse) {
        sv[id].pulse = us;
        PwmSetPulse(id, us);
    }
}

void
ServoInit(void)
{
    PwmInit();
    for (uint8_t i = 0; i < SERVO_COUNT; i++) {
        sv[i].start_d = 0;
        sv[i].target_d = 0;
        sv[i].now_d = 0;
        sv[i].busy = 0;
        sv[i].raw = 0;
        sv[i].enabled = 0;
        sv[i].pulse = AngleToPulse(i, 0);
        PwmSetPulse(i, sv[i].pulse);
    }
}

void
ServoStartStaggered(void)
{
    stagger_next = 0;
    stagger_t = SysMillis() - STAGGER_MS;   // 第一个立刻打开
}

uint8_t
ServoAllStarted(void)
{
    for (uint8_t i = 0; i < SERVO_COUNT; i++) {
        if (!sv[i].enabled) {
            return 0;
        }
    }
    return 1;
}

void
ServoMoveTo(uint8_t id, int16_t angle_d, uint16_t dur_ms)
{
    if (id >= SERVO_COUNT) {
        return;
    }
    ServoState *s = &sv[id];
    if (s->raw) {   // 从标定模式回来：用当前脉宽反算角度作为起点
        s->raw = 0;
        s->now_d = PulseToAngle(id, s->pulse);
    }
    s->start_d = s->now_d;
    s->target_d = angle_d;
    s->t0 = SysMillis();
    s->dur = dur_ms;
    if (dur_ms == 0 || !s->enabled) {   // 还没上电的舵机直接把起始位置设好，上电时就到这个位置
        s->now_d = angle_d;
        s->busy = 0;
        Apply(id);
    } else {
        s->busy = 1;
    }
}

void
ServoMovePose(const int16_t pose[SERVO_LEG_COUNT], uint16_t dur_ms)
{
    for (uint8_t i = 0; i < SERVO_LEG_COUNT; i++) {
        ServoMoveTo(i, pose[i], dur_ms);
    }
}

void
ServoStopAll(void)
{
    for (uint8_t i = 0; i < SERVO_COUNT; i++) {
        sv[i].target_d = sv[i].now_d;
        sv[i].busy = 0;
    }
}

uint8_t
ServoIsBusy(uint8_t id)
{
    return (id < SERVO_COUNT) ? sv[id].busy : 0;
}

uint8_t
ServoAnyLegBusy(void)
{
    for (uint8_t i = 0; i < SERVO_LEG_COUNT; i++) {
        if (sv[i].busy) {
            return 1;
        }
    }
    return 0;
}

void
ServoSetRawUs(uint8_t id, uint16_t pulse_us)
{
    if (id >= SERVO_COUNT) {
        return;
    }
    // 标定时也要守住绝对范围，防止误操作打到舵机内部限位
    if (pulse_us < 500) {
        pulse_us = 500;
    }
    if (pulse_us > 2500) {
        pulse_us = 2500;
    }
    sv[id].raw = 1;
    sv[id].busy = 0;
    sv[id].pulse = pulse_us;
    PwmSetPulse(id, pulse_us);
}

int16_t
ServoGetAngle(uint8_t id)
{
    return (id < SERVO_COUNT) ? sv[id].now_d : 0;
}

uint16_t
ServoGetPulse(uint8_t id)
{
    return (id < SERVO_COUNT) ? sv[id].pulse : 0;
}

const char *
ServoName(uint8_t id)
{
    return (id < SERVO_COUNT) ? servo_name[id] : "?";
}

void
ServoManager(void)
{
    uint32_t now = SysMillis();

    // 逐个上电：每 80 ms 打开一路
    if (stagger_next < SERVO_COUNT && now - stagger_t >= STAGGER_MS) {
        stagger_t = now;
        sv[stagger_next].enabled = 1;
        PwmOutputEnable(stagger_next, 1);
        stagger_next++;
    }

    if (now - update_t < SERVO_UPDATE_MS) {
        return;
    }
    update_t = now;

    for (uint8_t i = 0; i < SERVO_COUNT; i++) {
        ServoState *s = &sv[i];
        if (!s->busy || s->raw) {
            continue;
        }
        uint32_t el = now - s->t0;
        if (el >= s->dur) {
            s->now_d = s->target_d;
            s->busy = 0;
        } else {
            uint32_t k = Smooth(el * 1024U / s->dur);
            s->now_d = (int16_t) (s->start_d + (int32_t) (s->target_d - s->start_d) * (int32_t) k / 1024);
        }
        Apply(i);
    }
}
