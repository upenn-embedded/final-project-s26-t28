// action.c：关键帧动作播放器

#include "servo.h"
#include "action.h"

typedef struct {
    int16_t pose[SERVO_LEG_COUNT];   // FL_HIP, FL_KNEE, FR_HIP, FR_KNEE, RL_HIP, RL_KNEE, RR_HIP, RR_KNEE
    uint16_t ms;                     // 从上一帧转到这一帧用的时间
} ActionFrame;

typedef struct {
    const ActionFrame *frames;
    uint8_t count;
} Action;

// ======== 招手 ========
// 蜘蛛腿抬不起大腿，所以“抬爪”= 左前膝往外上方收 70°，脚离地；“挥手”= 左前髋前后摆 ±25°，同时膝轻微上下动。
// 抬腿前两条后腿的膝先收 30°，身体往后坐，重心落在另外三条腿围成的三角形里，抬起左前腿时不会往前倒。
#define WAVE_LEAN   300    // 后膝收起，身体后坐
#define WAVE_LIFT   820    // 左前膝抬起 82°，小腿接近水平（FL_KNEE 1420 - 911 = 509 µs，已到舵机极限 500 µs）
                           // 想让小腿斜向上 45° 需要转 135°，超出舵机行程，只能把小腿舵机臂往上挪 3 到 4 齿后重新标定
#define WAVE_SWING  250    // 左前髋摆幅
#define WAVE_FLICK  200    // 挥手时膝再上下动一点，像在甩爪子

static const ActionFrame wave_frames[] = {
    {{0, 0, 0, 0, 0, WAVE_LEAN, 0, WAVE_LEAN}, 400},                                                   // 身体后坐
    {{0, WAVE_LIFT, 0, 0, 0, WAVE_LEAN, 0, WAVE_LEAN}, 400},                                           // 抬起左前腿
    {{WAVE_SWING, WAVE_LIFT - WAVE_FLICK, 0, 0, 0, WAVE_LEAN, 0, WAVE_LEAN}, 250},                     // 挥 1
    {{-WAVE_SWING, WAVE_LIFT, 0, 0, 0, WAVE_LEAN, 0, WAVE_LEAN}, 250},
    {{WAVE_SWING, WAVE_LIFT - WAVE_FLICK, 0, 0, 0, WAVE_LEAN, 0, WAVE_LEAN}, 250},                     // 挥 2
    {{-WAVE_SWING, WAVE_LIFT, 0, 0, 0, WAVE_LEAN, 0, WAVE_LEAN}, 250},
    {{WAVE_SWING, WAVE_LIFT - WAVE_FLICK, 0, 0, 0, WAVE_LEAN, 0, WAVE_LEAN}, 250},                     // 挥 3
    {{-WAVE_SWING, WAVE_LIFT, 0, 0, 0, WAVE_LEAN, 0, WAVE_LEAN}, 250},
    {{0, WAVE_LIFT, 0, 0, 0, WAVE_LEAN, 0, WAVE_LEAN}, 200},                                           // 回中
    {{0, 0, 0, 0, 0, WAVE_LEAN, 0, WAVE_LEAN}, 400},                                                   // 放下
    {{0, 0, 0, 0, 0, 0, 0, 0}, 400},                                                                   // 站直
};

static const Action actions[ACTION_COUNT] = {
    {wave_frames, sizeof(wave_frames) / sizeof(wave_frames[0])},
};

static const Action *cur = 0;
static uint8_t next_frame = 0;

void
ActionInit(void)
{
    cur = 0;
    next_frame = 0;
}

uint8_t
ActionStart(ActionId id)
{
    if (cur != 0 || id >= ACTION_COUNT) {
        return 0;
    }
    cur = &actions[id];
    next_frame = 0;
    return 1;
}

void
ActionStop(void)
{
    if (cur != 0) {
        ServoStopAll();
    }
    cur = 0;
}

uint8_t
ActionIsActive(void)
{
    return cur != 0;
}

void
ActionManager(void)
{
    if (cur == 0 || ServoAnyLegBusy()) {
        return;
    }
    if (next_frame >= cur->count) {   // 最后一帧也转完了
        cur = 0;
        return;
    }
    const ActionFrame *f = &cur->frames[next_frame++];
    ServoMovePose(f->pose, f->ms);
}
