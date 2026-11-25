// gait.c：相位驱动的小跑步态，20 ms 一拍
//
// 状态：
//   IDLE      不走，腿由别的模块控制（姿态、标定）
//   TO_STAND  收到行走指令，先用 400 ms 回到站立姿态
//   WALK      行走；指令归零后步幅和抬腿高度慢慢减到 0，回到站立后进入 IDLE
//
// 步幅和抬腿高度都有变化速度限制，起步、停下、改变速度时不会突然跳动。

#include "sys.h"
#include "servo.h"
#include "gait.h"

// ======== 可调参数（组装后按实物调整）========
#define GAIT_TICK_MS        20
#define GAIT_PERIOD_MS      600    // 一个步态周期
#define GAIT_HIP_AMP_MAX    200    // 髋关节最大摆幅 ±20.0°（0.1° 单位）
#define GAIT_KNEE_LIFT      250    // 摆动相中点膝关节多收 25.0°
#define GAIT_AMP_RATE       10     // 步幅每拍最多变化 1.0°，满步幅约 0.4 s 建立
#define GAIT_LIFT_RATE      70     // 抬腿系数每拍最多变化 70/1024，约 0.3 s 建立
#define GAIT_TO_STAND_MS    400
#define GAIT_CMD_MIN        30     // 指令绝对值小于它视为 0

#define PHASE_FULL          1000   // 一个周期 = 1000
#define PHASE_HALF          500

typedef enum {
    GAIT_IDLE = 0,
    GAIT_TO_STAND,
    GAIT_WALK,
} GaitState;

// 每条腿：髋、膝舵机编号，是否左侧，相位偏移
typedef struct {
    uint8_t hip;
    uint8_t knee;
    uint8_t left;
    uint16_t offset;
} GaitLeg;

static const GaitLeg legs[4] = {
    {SERVO_FL_HIP, SERVO_FL_KNEE, 1, 0},            // 左前、右后一组
    {SERVO_FR_HIP, SERVO_FR_KNEE, 0, PHASE_HALF},   // 右前、左后一组
    {SERVO_RL_HIP, SERVO_RL_KNEE, 1, PHASE_HALF},
    {SERVO_RR_HIP, SERVO_RR_KNEE, 0, 0},
};

static const char *const state_name[] = {"idle", "to_stand", "walk"};

static GaitState state = GAIT_IDLE;
static int16_t cmd_speed = 0;
static int16_t cmd_turn = 0;
static int16_t amp_left = 0;      // 当前左侧步幅（0.1°），负数表示后退
static int16_t amp_right = 0;
static int16_t lift = 0;          // 抬腿系数 0..1024
static uint32_t phase_ms = 0;
static uint32_t tick_t = 0;

// S 形插值，p = 0..1024，返回 0..1024（和 servo.c 相同）
static int32_t
Smooth(int32_t p)
{
    return (p * p * (3 * 1024 - 2 * p)) >> 20;
}

static int16_t
Clamp(int32_t v, int32_t lo, int32_t hi)
{
    if (v < lo) {
        return (int16_t) lo;
    }
    if (v > hi) {
        return (int16_t) hi;
    }
    return (int16_t) v;
}

// 当前值向目标值靠近，每次最多走 rate
static int16_t
Approach(int16_t now, int16_t target, int16_t rate)
{
    if (now < target) {
        return (int16_t) ((target - now > rate) ? now + rate : target);
    }
    if (now > target) {
        return (int16_t) ((now - target > rate) ? now - rate : target);
    }
    return now;
}

static uint8_t
CommandIsZero(void)
{
    return (cmd_speed > -GAIT_CMD_MIN && cmd_speed < GAIT_CMD_MIN && cmd_turn > -GAIT_CMD_MIN && cmd_turn < GAIT_CMD_MIN);
}

static uint8_t
AtStand(void)
{
    for (uint8_t i = 0; i < SERVO_LEG_COUNT; i++) {
        if (ServoGetAngle(i) != 0) {
            return 0;
        }
    }
    return 1;
}

// 一条腿在相位 p（0..999）、步幅 amp 下的髋、膝角度
static void
LegAngles(uint16_t p, int16_t amp, int16_t *hip, int16_t *knee)
{
    if (p < PHASE_HALF) {
        // 摆动相：髋从 -amp S 形摆到 +amp，膝按抛物线 4s(1-s) 收起再放下
        int32_t s = (int32_t) p * 1024 / PHASE_HALF;   // 0..1024
        *hip = (int16_t) (-amp + 2 * (int32_t) amp * Smooth(s) / 1024);
        int32_t arc = 4 * s * (1024 - s) / 1024;        // 0..1024，中点最大
        *knee = (int16_t) ((int32_t) GAIT_KNEE_LIFT * arc / 1024 * lift / 1024);
    } else {
        // 支撑相：髋从 +amp 匀速推到 -amp，膝保持站立角度
        int32_t s = (int32_t) (p - PHASE_HALF) * 1024 / PHASE_HALF;
        *hip = (int16_t) (amp - 2 * (int32_t) amp * s / 1024);
        *knee = 0;
    }
}

static void
WalkTick(void)
{
    // 1. 目标步幅：左右两侧 = 速度 ± 转向
    int16_t tl = 0;
    int16_t tr = 0;
    int16_t tlift = 0;
    if (!CommandIsZero()) {
        int32_t l = Clamp((int32_t) cmd_speed + cmd_turn, -512, 512);
        int32_t r = Clamp((int32_t) cmd_speed - cmd_turn, -512, 512);
        tl = (int16_t) (l * GAIT_HIP_AMP_MAX / 512);
        tr = (int16_t) (r * GAIT_HIP_AMP_MAX / 512);
        tlift = 1024;
    }
    amp_left = Approach(amp_left, tl, GAIT_AMP_RATE);
    amp_right = Approach(amp_right, tr, GAIT_AMP_RATE);
    lift = Approach(lift, tlift, GAIT_LIFT_RATE);

    // 2. 推进相位
    phase_ms += GAIT_TICK_MS;
    if (phase_ms >= GAIT_PERIOD_MS) {
        phase_ms -= GAIT_PERIOD_MS;
    }
    uint16_t base = (uint16_t) (phase_ms * PHASE_FULL / GAIT_PERIOD_MS);

    // 3. 四条腿
    for (uint8_t i = 0; i < 4; i++) {
        const GaitLeg *g = &legs[i];
        uint16_t p = (uint16_t) ((base + g->offset) % PHASE_FULL);
        int16_t hip, knee;
        LegAngles(p, g->left ? amp_left : amp_right, &hip, &knee);
        ServoMoveTo(g->hip, hip, 0);    // dur = 0：本拍直接到位，平滑由步态曲线本身保证
        ServoMoveTo(g->knee, knee, 0);
    }

    // 4. 指令归零、步幅和抬腿都减到 0：腿已经回到站立，结束
    if (CommandIsZero() && amp_left == 0 && amp_right == 0 && lift == 0) {
        static const int16_t stand[SERVO_LEG_COUNT] = {0};
        ServoMovePose(stand, 0);
        state = GAIT_IDLE;
    }
}

void
GaitInit(void)
{
    state = GAIT_IDLE;
    cmd_speed = 0;
    cmd_turn = 0;
    amp_left = 0;
    amp_right = 0;
    lift = 0;
    phase_ms = 0;
}

void
GaitSetCommand(int16_t speed, int16_t turn)
{
    cmd_speed = speed;
    cmd_turn = turn;
}

void
GaitHalt(void)
{
    ServoStopAll();
    GaitInit();
}

uint8_t
GaitIsActive(void)
{
    return state != GAIT_IDLE;
}

const char *
GaitStateName(void)
{
    return state_name[state];
}

void
GaitManager(void)
{
    uint32_t now = SysMillis();
    if (now - tick_t < GAIT_TICK_MS) {
        return;
    }
    tick_t = now;

    switch (state) {
    case GAIT_IDLE:
        if (!CommandIsZero()) {
            phase_ms = 0;
            amp_left = 0;
            amp_right = 0;
            lift = 0;
            if (AtStand()) {
                state = GAIT_WALK;
            } else {
                static const int16_t stand[SERVO_LEG_COUNT] = {0};
                ServoMovePose(stand, GAIT_TO_STAND_MS);
                state = GAIT_TO_STAND;
            }
        }
        break;

    case GAIT_TO_STAND:
        if (!ServoAnyLegBusy()) {
            state = GAIT_WALK;
        }
        break;

    case GAIT_WALK:
        WalkTick();
        break;
    }
}
