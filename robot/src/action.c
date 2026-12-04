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
// 蜘蛛腿抬不起大腿，所以“抬爪”= 左前膝往外上方收，脚离地；“挥手”= 左前髋前后摆，同时膝上下甩。
//
// 防止抬腿时倒下（12-02 实测原来的做法会往左前方倒）：
// 四条腿是 X 形站立，重心正好落在“右前脚—左后脚”这条对角线上，抬起左前腿后只剩三条腿，
// 重心在三角形的边上，稍微一晃就往左前倒。所以抬腿前先把支撑三角形往左前方“撑大”：
//   右前髋 + 往前摆：右前脚往前、往中间挪；左后髋 + 往前摆：左后脚往前挪。
//   这样“右前—左后”这条边移到了身体中心的左前方，重心就落在三角形里面了。
//   再把右后膝收一点，身体往右后方歪，重心再往三角形中间挪一些。
// 这几个数是按几何估的，站不稳就加大 WAVE_BRACE / WAVE_TILT，太别扭就减小。
#define WAVE_BRACE  250    // 右前髋、左后髋往前摆 25°，撑大支撑三角形
#define WAVE_TILT   300    // 右后膝收 30°，身体往右后歪
#define WAVE_LEAN   150    // 左后膝收 15°，后半身稍微压低
#define WAVE_LIFT   1200   // 左前膝抬起 120°，小臂抬过水平（FL_KNEE 1968 - 1333 = 635 µs，下限 500 µs，还有余量）
#define WAVE_SWING  250    // 左前髋前后摆 ±25°
#define WAVE_FLICK  300    // 挥的时候小臂再上下甩 30°（在 120° 和 90° 之间）

#define WAVE_BASE(fl_hip, fl_knee) {fl_hip, fl_knee, WAVE_BRACE, 0, WAVE_BRACE, WAVE_LEAN, 0, WAVE_TILT}

static const ActionFrame wave_frames[] = {
    {WAVE_BASE(0, 0), 500},                                         // 先撑稳：右前、左后脚往前挪，身体往右后歪
    {WAVE_BASE(0, WAVE_LIFT), 450},                                 // 抬起左前腿，小臂抬高
    {WAVE_BASE(WAVE_SWING, WAVE_LIFT - WAVE_FLICK), 250},           // 挥 1
    {WAVE_BASE(-WAVE_SWING, WAVE_LIFT), 250},
    {WAVE_BASE(WAVE_SWING, WAVE_LIFT - WAVE_FLICK), 250},           // 挥 2
    {WAVE_BASE(-WAVE_SWING, WAVE_LIFT), 250},
    {WAVE_BASE(WAVE_SWING, WAVE_LIFT - WAVE_FLICK), 250},           // 挥 3
    {WAVE_BASE(-WAVE_SWING, WAVE_LIFT), 250},
    {WAVE_BASE(0, WAVE_LIFT), 200},                                 // 回中
    {WAVE_BASE(0, 0), 450},                                         // 放下左前腿
    {{0, 0, 0, 0, 0, 0, 0, 0}, 450},                                // 站直
};

// ======== 摇尾巴（被摸下巴时）========
// 没有尾巴，就扭屁股：两条后腿的髋一个往前一个往后（±WAG_SWING），屁股就左右甩；
// 同时往前甩的那一侧后膝稍微收一点，身体跟着左右轻轻晃。
// 先把两条前膝收起 WAG_BOW，前身压低、屁股翘着，像狗狗开心时的“邀玩鞠躬”，后腿扭起来更明显。
#define WAG_BOW    250    // 前膝收 25°，前身压低
#define WAG_SWING  200    // 后髋摆 ±20°
#define WAG_ROLL   100    // 后膝跟着收 10°，身体左右晃
#define WAG_MS     170    // 一次甩的时间，左右各一次约 0.34 s，接近狗摇尾巴的节奏

#define WAG_L {0, WAG_BOW, 0, WAG_BOW, WAG_SWING, WAG_ROLL, -WAG_SWING, 0}
#define WAG_R {0, WAG_BOW, 0, WAG_BOW, -WAG_SWING, 0, WAG_SWING, WAG_ROLL}

static const ActionFrame wag_frames[] = {
    {{0, WAG_BOW, 0, WAG_BOW, 0, 0, 0, 0}, 350},   // 前身压低
    {WAG_L, WAG_MS}, {WAG_R, WAG_MS},              // 扭 1
    {WAG_L, WAG_MS}, {WAG_R, WAG_MS},              // 扭 2
    {WAG_L, WAG_MS}, {WAG_R, WAG_MS},              // 扭 3
    {WAG_L, WAG_MS}, {WAG_R, WAG_MS},              // 扭 4
    {{0, WAG_BOW, 0, WAG_BOW, 0, 0, 0, 0}, 200},   // 回中
    {{0, 0, 0, 0, 0, 0, 0, 0}, 350},               // 站直
};

// ======== 挥魔杖（曼波，expelliarmus）========
// 和招手左右对称：抬的是右前腿，所以撑稳的方式也镜像过来：
//   左前髋、右后髋往前摆 WAVE_BRACE（撑大“左前—右后”这条支撑边），左后膝收 WAVE_TILT（身体往左后歪），
//   右后膝收 WAVE_LEAN（后半身稍微压低）。
// 右前腿抬起后，小臂斜着往前上方指（像举着魔杖），然后髋和膝一起按正弦 / 余弦小幅度摆，
// 爪尖就在身体侧面画一个小圆（半径约 WAND_R），画三圈；最后往前一戳“施咒”，停一下再放下。
// 画圈太小看不出来就加大 WAND_R，抖得厉害就加大 WAND_STEP_MS。
#define WAND_LIFT      1000   // 右前膝抬起 100°，小臂往前上方指
#define WAND_HIP       100    // 画圈时右前髋的中心，往前 10°
#define WAND_R         120    // 画圈半径：髋、膝各 ±12°
#define WAND_R45       85     // WAND_R × cos 45°
#define WAND_STEP_MS   90     // 圆上每走 45° 用的时间，一圈约 0.7 s
#define WAND_CAST_HIP  350    // 最后一戳：右前髋往前 35°
#define WAND_CAST_KNEE 750    // 同时小臂放低到 75°，爪尖往前指

#define WAND_BASE(fr_hip, fr_knee) {WAVE_BRACE, 0, fr_hip, fr_knee, 0, WAVE_TILT, WAVE_BRACE, WAVE_LEAN}
#define WAND_AT(dh, dk) {WAND_BASE(WAND_HIP + (dh), WAND_LIFT + (dk)), WAND_STEP_MS}
#define WAND_CIRCLE                                                                                   \
    WAND_AT(WAND_R, 0), WAND_AT(WAND_R45, WAND_R45), WAND_AT(0, WAND_R), WAND_AT(-WAND_R45, WAND_R45), \
        WAND_AT(-WAND_R, 0), WAND_AT(-WAND_R45, -WAND_R45), WAND_AT(0, -WAND_R), WAND_AT(WAND_R45, -WAND_R45)

static const ActionFrame wand_frames[] = {
    {WAND_BASE(0, 0), 500},                            // 先撑稳：左前、右后脚往前挪，身体往左后歪
    {WAND_BASE(WAND_HIP, WAND_LIFT), 450},             // 抬起右前腿，举起“魔杖”
    WAND_CIRCLE,                                       // 画圈 1
    WAND_CIRCLE,                                       // 画圈 2
    WAND_CIRCLE,                                       // 画圈 3
    {WAND_BASE(WAND_HIP, WAND_LIFT), WAND_STEP_MS},    // 回到圆心
    {WAND_BASE(-100, WAND_LIFT + 100), 200},           // 往后收一下蓄力
    {WAND_BASE(WAND_CAST_HIP, WAND_CAST_KNEE), 160},   // 往前一戳：Expelliarmus!
    {WAND_BASE(WAND_CAST_HIP, WAND_CAST_KNEE), 400},   // 停住 0.4 s
    {WAND_BASE(0, 0), 450},                            // 放下右前腿
    {{0, 0, 0, 0, 0, 0, 0, 0}, 450},                   // 站直
};

// ======== 跳舞（曼波，来跳支舞）========
// 音乐约 130 BPM，一拍约 460 ms，每拍换一个动作。四个脚都不离地，不会倒：
//   左右晃：一侧两个膝收 DANCE_SWAY，身体往那边歪；
//   扭腰：左边两条腿往前、右边两条腿往后（髋 ±DANCE_TWIST），身体左右扭；
//   上下颠：四个膝一起收 DANCE_BOB 再伸直；
//   扭屁股：和摸下巴的摇尾巴一样，前身压低，后髋一前一后。
// 一遍 16 拍，最后一拍回到站立，方便接着跳下一遍。节拍对不上就改 DANCE_BEAT_MS。
#define DANCE_BEAT_MS 460
#define DANCE_SWAY    300
#define DANCE_TWIST   180
#define DANCE_BOB     350

#define DANCE_L      {0, DANCE_SWAY, 0, 0, 0, DANCE_SWAY, 0, 0}
#define DANCE_R      {0, 0, 0, DANCE_SWAY, 0, 0, 0, DANCE_SWAY}
#define DANCE_TW_A   {DANCE_TWIST, 0, -DANCE_TWIST, 0, DANCE_TWIST, 0, -DANCE_TWIST, 0}
#define DANCE_TW_B   {-DANCE_TWIST, 0, DANCE_TWIST, 0, -DANCE_TWIST, 0, DANCE_TWIST, 0}
#define DANCE_DOWN   {0, DANCE_BOB, 0, DANCE_BOB, 0, DANCE_BOB, 0, DANCE_BOB}
#define DANCE_STAND  {0, 0, 0, 0, 0, 0, 0, 0}

static const ActionFrame dance_frames[] = {
    {DANCE_L, DANCE_BEAT_MS}, {DANCE_R, DANCE_BEAT_MS}, {DANCE_L, DANCE_BEAT_MS}, {DANCE_R, DANCE_BEAT_MS},          // 左右晃
    {DANCE_TW_A, DANCE_BEAT_MS}, {DANCE_TW_B, DANCE_BEAT_MS}, {DANCE_TW_A, DANCE_BEAT_MS}, {DANCE_TW_B, DANCE_BEAT_MS},  // 扭腰
    {DANCE_DOWN, DANCE_BEAT_MS}, {DANCE_STAND, DANCE_BEAT_MS}, {DANCE_DOWN, DANCE_BEAT_MS}, {DANCE_STAND, DANCE_BEAT_MS},  // 上下颠
    {WAG_L, DANCE_BEAT_MS}, {WAG_R, DANCE_BEAT_MS}, {WAG_L, DANCE_BEAT_MS},                                            // 扭屁股
    {DANCE_STAND, DANCE_BEAT_MS},                                                                                      // 回到站立
};

static const Action actions[ACTION_COUNT] = {
    {wave_frames, sizeof(wave_frames) / sizeof(wave_frames[0])},
    {wag_frames, sizeof(wag_frames) / sizeof(wag_frames[0])},
    {wand_frames, sizeof(wand_frames) / sizeof(wand_frames[0])},
    {dance_frames, sizeof(dance_frames) / sizeof(dance_frames[0])},
};

static const Action *cur = 0;
static int8_t cur_id = -1;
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
    cur_id = (int8_t) id;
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

int8_t
ActionCurrent(void)
{
    return cur != 0 ? cur_id : -1;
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
