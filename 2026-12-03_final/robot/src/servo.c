// servo.c：角度 -> 脉宽，限位，S 形平滑插值，逐个上电

#include "sys.h"
#include "pwm.h"
#include "servo.h"
#include "debug.h"

// SG92R：500 µs ~ 2500 µs 大约对应 0° ~ 180°，即 2000 µs / 1800（0.1°）= 10/9 µs 每 0.1°
#define US_PER_DECI_NUM   10
#define US_PER_DECI_DEN   9
#define STAGGER_MS        150

typedef struct {
    uint16_t center_us;   // 站立姿态时的脉宽（标定得到）
    int8_t dir;           // +1 或 -1
    uint16_t min_us;      // 机械限位，防止关节撞到机身
    uint16_t max_us;
} ServoCal;

// ======== 标定表（2026-11-30 第三次实测：舵盘全部重装后，在站立姿态下标定）========
// 站立姿态（角度 0）= 大腿斜 45° 朝四个角伸出、小腿竖直。下面的 center_us 就是这个姿态时的实测脉宽。
// 上一版（2026-11-24）：1316 1486 1276 1519 1234 1485 1610 1394（舵盘重装后作废）
// 方向 dir：髋 + = 脚往前，左侧 -1、右侧 +1（前后腿相同）；膝 + = 小腿往外上方收；实测 FL -1、FR +1、RL +1、RR -1（趴下时四条小腿都往外上方抬）。
// 重新标定的方法：按 A 站立，按 Y 进标定模式，把每个关节调到站立位置，按 Y 退出时串口会打印 8 个脉宽，填到这里。
static const ServoCal servo_cal[SERVO_COUNT] = {
    {1057, -1, 600, 2400},   // FL_HIP
    {1968, -1, 500, 2400},   // FL_KNEE（招手时要抬到最高，下限放到舵机极限 500 µs）
    {1924, +1, 600, 2400},   // FR_HIP
    { 958, +1, 600, 2400},   // FR_KNEE
    {1949, -1, 600, 2400},   // RL_HIP
    {1011, +1, 600, 2400},   // RL_KNEE
    {1182, +1, 600, 2400},   // RR_HIP
    {1902, -1, 600, 2400},   // RR_KNEE
    {1500, +1, 600, 2400},   // FEED（coilgun 舵机，未标定）
    {1500, +1, 600, 2400},   // RELEASE（备用）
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
static uint8_t hold = 0;                     // 1 = ServoHoldAll 之后，忽略角度命令（标定模式的直接给脉宽仍然有效）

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
    if (hold) {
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

void
ServoHoldAll(uint16_t pulse_us)
{
    for (uint8_t i = 0; i < SERVO_COUNT; i++) {
        ServoSetRawUs(i, pulse_us);
    }
    hold = 1;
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

    // 逐个上电：每 150 ms 打开一路
    if (stagger_next < SERVO_COUNT && now - stagger_t >= STAGGER_MS) {
        stagger_t = now;
        sv[stagger_next].enabled = 1;
        PwmOutputEnable(stagger_next, 1);
        DebugPuts("[servo] enable #");
        DebugPutInt(stagger_next);
        DebugPuts(" ");
        DebugPuts(ServoName(stagger_next));
        DebugPuts(" t=");
        DebugPutInt((int32_t) now);
        DebugPuts(" ms\n");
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
