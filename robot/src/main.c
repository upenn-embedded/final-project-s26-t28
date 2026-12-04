// main.c：舵机和步态测试程序（NUCLEO-G474RE + ESP32 蓝牙桥 + Xbox 手柄）
//
// 上电：10 个舵机每隔 150 ms 依次通电，摆到“坐下”姿态。
//
// 手柄操作：
//   A          站立（所有腿部关节回到标定的 0°）
//   B          坐下
//   X          趴下
//   Y          进入 / 退出标定模式
//   按住 LB    发射器解锁；解锁状态下新按下 RB 发射一次（按住 LB 时 RB 是发射，不是招手）
//   单按 RB    招手：身体后坐，左前腿抬起挥三下（站着不动时才能触发；Switch 上是 R）
//   ZR         SD 卡测试：从卡上放 DOGX/SONG.WAV（曼波波），再按一下停
//   左摇杆     行走：上下 = 前进 / 后退，左右 = 转向（推杆时如果不在站立姿态，先站起来再走）
//              行走中 A / B / X 无效，松开摇杆停下后才能换姿态
//
// 标定模式（Y 进入）：
//   方向键 上 / 下   选择舵机 0..9（串口会打印名字）
//   左摇杆 左右      连续调节当前舵机的脉宽，推到底约 400 µs/s
//   方向键 左 / 右   脉宽 -10 / +10 µs 微调
//   X                打印当前舵机的脉宽
//   把每个关节调到站立位置，记下脉宽，填进 servo.c 的 center_us。
//
// 表情：两块 TFT 当眼睛（见 face_app.h）。坐下 = 开心，站立 / 行走 = 吐舌头，趴下 = 睡觉，招手 = 开心。
//
// 语音（普通模式先说唤醒词 "Hello Robot"）：stand up / sit down / lie down / goodbye = 站起 / 坐下 / 趴下 / 招手。
// 隐藏模式：说“哈基米南北绿豆”进入（放“开”）。进入后唤醒词换成“曼波在吗”（它会放一段回答的音频），"Hello Robot" 不再有效；
// 用“曼波在吗”唤醒后说“来首歌，曼波”，把曼波波放一遍（放的时候再说一次就停）；
// 姿态命令换成“曼波起立 / 曼波坐下 / 曼波趴下”（普通模式的 stand up 等不再有效），各有自己的回答音频；再说“哈基米南北绿豆”退出，3 分钟没收到隐藏模式的命令也自动退出。
//
// 低电量：电池低于 6.5 V（每节 3.25 V）持续 3 秒，自动趴下、眼睛变困，手柄和语音的动作命令都不执行，充电回到 6.9 V 以上恢复。
//
// 断线（200 ms 收不到有效帧，或手柄断开）：停止行走，腿停在当前位置，发射器失去解锁。
// 调试信息：ST-LINK 虚拟串口，115200 8N1。

#include "stm32g4xx.h"
#include "sys.h"
#include "debug.h"
#include "servo.h"
#include "radio.h"
#include "coilgun.h"
#include "gait.h"
#include "action.h"
#include "i2c1.h"
#include "sen0539.h"
#include "face_app.h"
#include "face_lcd.h"
#include "sound.h"
#include "battery.h"
#include "imu.h"
#include "us100.h"
#include "sdaudio.h"
#include <math.h>

#define APP_TICK_MS        20
#define POSE_MOVE_MS       700
#define CAL_JOG_DIV        64     // 摇杆值 / 64 = 每 20 ms 改变的微秒数
#define CAL_STEP_US        10
#define CAL_REPORT_MS      500
#define STATUS_REPORT_MS   1000
#define FACE_ENABLE        1      // 0 = 不初始化屏幕、不刷新表情（排查问题时用）
#define FACE_PIN_TEST      0      // 1 = 屏幕接线测试：6 根信号线轮流拉高 3 秒，用万用表在屏幕排针上量
#define VOICE_VOLUME       6      // 语音模块自带喇叭的音量（1 ~ 7），12-03 从 3 调到 6
#define VOICE_LEARN_VOLUME 7      // 学语音时用最大音量，提示听得清
#define VOICE_TRAIN_MODE   0      // 1 = 训练语音：模块音量调大、开着播报，串口只打印识别到的 CMDID，不做任何动作；学完改回 0
#define SERVO_MID_TEST     0      // 1 = 所有舵机固定在 1500 µs（行程中点），其他功能照常，动作命令只换表情不动舵机，Y 标定模式仍能调舵机；装舵盘、重新标定用，平时改回 0

// 姿态：8 个腿部关节的角度（0.1°），顺序同 servo.h。左右两侧已经用 dir 统一方向，所以数值左右相同。
// 蜘蛛式腿：髋舵机竖装，大腿在水平面里摆，正 = 脚往前；膝舵机在大腿外端，正 = 小腿往外上方收（抬脚）。
// 站立 = 大腿斜 45° 伸出、小腿竖直（标定见 servo.c）。脚着地时膝往正方向转，这个角的机身就下沉。
static const int16_t pose_stand[SERVO_LEG_COUNT] = {0, 0, 0, 0, 0, 0, 0, 0};
static const int16_t pose_sit[SERVO_LEG_COUNT] = {0, 0, 0, 0, 0, 550, 0, 550};      // 后膝收起 55°，屁股下沉（12-02 从 45° 改成 55°，小腿抬高一点）
static const int16_t pose_lie[SERVO_LEG_COUNT] = {0, 600, 0, 600, 0, 600, 0, 600};  // 四个膝都收起，肚子贴地

static uint8_t cal_mode = 0;
static uint8_t low_power = 0;   // 电池 CRITICAL：趴下休息，不接受动作命令，充上电（回到 ok）才恢复
static uint8_t held = 0;        // 被抱起来了：腿在划、表情紧张，手柄和语音的动作命令都不执行
static uint8_t cal_sel = 0;
static int32_t cal_us = 1500;
static int32_t cal_acc = 0;

static uint32_t app_t = 0;
static uint8_t hachimi = 0;     // 哈基米隐藏模式（语音打开）
static FacePose face_want = FACE_HAPPY_SIT;   // 按当前姿态应该显示的表情（哈基米模式退出后恢复成它）
static uint8_t kao_event_on = 0;              // 哈基米模式里正在显示“事件脸”，声音放完就换回姿态对应的颜文字
static FacePose kao_event = FACE_HACHIMI;
static uint32_t kao_event_t = 0;
static uint32_t hachimi_t = 0;
static uint8_t song_on = 0;     // 1 = 现在喇叭里放的是曼波波
static uint8_t snoring = 0;     // 1 = 现在喇叭里放的是呼噜声（别的声音一开始放就清 0）
static uint8_t lanlian_next = 0; // 1 = “我他妈来了”放完以后接着从 SD 卡放蓝莲哈（曼波，前进四）
static uint8_t last_wake = 0;   // 最近一次是用哪个唤醒词唤醒的
static uint8_t go_on = 0;        // 1 = 曼波，前进四：正在全速往前走（走 GO_WALK_MS 就停）
static uint8_t learn_mode = 0;   // 1 = 学语音模式：串口只打印识别到的命令，语音不触发动作
static uint8_t dance_on = 0;     // 1 = 曼波在跳舞：音乐没放完，舞跳完一遍就接着跳；音乐一停就停
static uint8_t held_release = 0; // 1 = 紧张划腿时被摸了下巴，HeldManager 下一次就解除紧张、站好
static uint32_t last_cmd_t = 0;  // 最近一次收到命令（按键、语音、摸下巴）的时间，闲着随机叫用

static void
NoteActivity(void)
{
    last_cmd_t = SysMillis();
}

static void DoPose(const int16_t *pose, FacePose face, const char *clip, const char *msg);
static uint32_t report_t = 0;
static void LearnToggle(void);

#define GO_SPEED   512    // 前进四的速度：摇杆推到头（-512..512）
#define GO_WALK_MS 5000   // 前进四只走 5 s 就停下站好，音乐照样放完

static uint32_t go_t = 0;   // 开始走的时间

// 停止“前进四”的行走
static void
GoStop(void)
{
    if (go_on) {
        go_on = 0;
        GaitSetCommand(0, 0);   // 步态自己收步站好
        DebugPuts("[go] stop\n");
    }
}

// “盖住”表情：电量、雷电警告、红色警告。显示期间 SetFace() 只记下应该显示的表情，盖住结束后再换回去
static int8_t face_ovr = -1;          // -1 = 没有
static uint32_t face_ovr_until = 0;   // 0 = 一直盖着，直到 FaceOverrideClear()

// 姿态被接受时换表情（同一个表情重复设置不会重新过渡）
static void
SetFace(FacePose f)
{
    face_want = f;
    if (face_ovr >= 0) {
        return;
    }
    if (hachimi) {
        // 哈基米模式：换成对应的颜文字脸；有“事件脸”（回答、唱歌、I love you）时先显示事件脸
        if (kao_event_on) {
            f = kao_event;
        } else if (f == FACE_HAPPY_SIT) {
            f = FACE_K_SMILE;    // 坐下：^ ^
        } else if (f == FACE_PLAYFUL_STAND) {
            f = FACE_K_ROUND;    // 站立：◕ ◕
        } else if (f == FACE_SLEEPY_LIE) {
            f = FACE_K_SLEEP;    // 趴下：- -
        } else if (f == FACE_LOVE) {
            f = FACE_HACHIMI;    // 被摸下巴：> <
        }
    }
    if (FaceGetPose() == f) {
        return;
    }
    FaceAppSetPose(f, SysMillis());
    DebugPuts("[face] ");
    DebugPuts(FacePoseName(f));
    DebugPuts(" t=");
    DebugPutInt((int32_t) SysMillis());
    DebugPuts("\n");
}

static void
FaceOverride(FacePose f, uint32_t ms)
{
    face_ovr = (int8_t) f;
    face_ovr_until = ms ? SysMillis() + ms : 0;
    FaceAppSetPose(f, SysMillis());
    DebugPuts("[face] ");
    DebugPuts(FacePoseName(f));
    DebugPuts("\n");
}

static void
FaceOverrideClear(void)
{
    if (face_ovr >= 0) {
        face_ovr = -1;
        SetFace(face_want);
    }
}

static void
FaceOverrideManager(void)
{
    if (face_ovr >= 0 && face_ovr_until != 0 && (int32_t) (SysMillis() - face_ovr_until) >= 0) {
        FaceOverrideClear();
    }
}

// 哈基米模式的“事件脸”：显示到这次的声音放完为止（最少 0.8 s），然后换回当前姿态对应的颜文字
static void
KaoEvent(FacePose e)
{
    kao_event = e;
    kao_event_on = 1;
    kao_event_t = SysMillis();
    SetFace(face_want);
}

static void
KaoManager(void)
{
    if (!kao_event_on) {
        return;
    }
    if (!hachimi || (!SoundIsPlaying() && SysMillis() - kao_event_t >= 800)) {
        kao_event_on = 0;
        SetFace(face_want);
    }
}

static void
PrintCalLine(void)
{
    DebugPuts("CAL #");
    DebugPutInt(cal_sel);
    DebugPuts(" ");
    DebugPuts(ServoName(cal_sel));
    DebugPuts(" pulse=");
    DebugPutInt(cal_us);
    DebugPuts(" us\n");
}

static void
EnterCal(void)
{
    cal_mode = 1;
    cal_sel = 0;
    cal_acc = 0;
    ActionStop();
    GaitHalt();
    CoilAbort();
    FaceOverrideClear();
    cal_us = ServoGetPulse(cal_sel);
    DebugPuts("== calibration mode: dpad up/down select, left stick X jog, dpad left/right +-10us, X print, Y exit ==\n");
    PrintCalLine();
}

static void
ExitCal(void)
{
    cal_mode = 0;
    // 退出时把 8 个腿部舵机当前的脉宽一次打印出来，进标定前先按站立，这就是新的 center_us
    DebugPuts("== calibration mode off, leg pulses (center_us if entered from stand) ==\n");
    for (uint8_t i = 0; i < SERVO_LEG_COUNT; i++) {
        DebugPuts("  #");
        DebugPutInt(i);
        DebugPuts(" ");
        DebugPuts(ServoName(i));
        DebugPuts(" = ");
        DebugPutInt(ServoGetPulse(i));
        DebugPuts(" us\n");
    }
    ServoMovePose(pose_sit, POSE_MOVE_MS);
    SetFace(FACE_HAPPY_SIT);
}

static void
SelectServo(int8_t delta)
{
    int8_t s = (int8_t) cal_sel + delta;
    if (s < 0) {
        s = SERVO_COUNT - 1;
    }
    if (s >= SERVO_COUNT) {
        s = 0;
    }
    cal_sel = (uint8_t) s;
    cal_us = ServoGetPulse(cal_sel);
    cal_acc = 0;
    PrintCalLine();
}

static void
CalManager(const RadioInput *in, uint16_t pressed, uint8_t dpad)
{
    if (dpad & CTRL_DPAD_UP) {
        SelectServo(-1);
    }
    if (dpad & CTRL_DPAD_DOWN) {
        SelectServo(+1);
    }

    int32_t old = cal_us;
    if (dpad & CTRL_DPAD_LEFT) {
        cal_us -= CAL_STEP_US;
    }
    if (dpad & CTRL_DPAD_RIGHT) {
        cal_us += CAL_STEP_US;
    }
    cal_acc += in->lx;   // 累加余数，摇杆轻推也能慢慢走
    int32_t step = cal_acc / CAL_JOG_DIV;
    cal_acc -= step * CAL_JOG_DIV;
    cal_us += step;

    if (cal_us < 500) {
        cal_us = 500;
    }
    if (cal_us > 2500) {
        cal_us = 2500;
    }
    if (cal_us != old) {
        ServoSetRawUs(cal_sel, (uint16_t) cal_us);
    }
    if (pressed & CTRL_BTN_X) {
        PrintCalLine();
    }
}

// ZR：两只眼睛显示电量 3 s（左眼电池图标，右眼百分比）
#define BATTERY_SHOW_MS 3000

static void
ShowBattery(void)
{
    int pct = (BatteryState() == BATT_NONE) ? -1 : (int) BatteryPercent();
    FaceSetBattery(pct);
    FaceOverride(FACE_BATTERY, BATTERY_SHOW_MS);
    DebugPuts("[battery] ");
    DebugPutDeci(BatteryMillivolts() / 100);
    DebugPuts(" V ");
    DebugPutInt(pct);
    DebugPuts("%\n");
}

// ======== 电磁炮（手柄 L 充电、ZL 发射）========
// L：停下所有动作、坐下、眼睛变成雷电警告，开始充电（最多 3 s）。发射时保持坐姿。
// ZL（充电中）：先断充电再放电（coilgun.c），眼睛恢复正常。
// 3 s 内没按 ZL：自动停止充电，眼睛红色警告 2.5 s；要再发射得重新按 L 充电。
// 哈基米模式里 L、ZL 不响应；标定、被抱着、低电量、断线时也不能充电。
#define COIL_ALERT_MS 2500

static void DanceStop(void);

static void
CoilCancel(const char *why)
{
    if (CoilIsCharging()) {
        CoilAbort();
        DebugPuts("[coil] charge cancelled: ");
        DebugPuts(why);
        DebugPuts("\n");
    } else {
        CoilAbort();
    }
    if (face_ovr == (int8_t) FACE_ZAP) {
        FaceOverrideClear();
    }
}

// 返回 1 表示这一拍被电磁炮占用（充电中），手柄的其他操作都不执行
static uint8_t
CoilHandle(uint16_t pressed)
{
    if (hachimi) {
        return 0;   // 哈基米模式：L、ZL 直接不回应
    }
    if (CoilIsCharging()) {
        GaitSetCommand(0, 0);
        if (pressed & CTRL_BTN_LT) {
            CoilFire();   // 先断充电，再放电
            DebugPuts("[coil] FIRE\n");
            FaceOverrideClear();
            SetFace(FACE_HAPPY_SIT);   // 发射后保持坐着
        }
        return 1;
    }
    if (pressed & CTRL_BTN_LB) {
        if (CoilGetState() != COIL_IDLE) {
            DebugPuts("[coil] L ignored: still firing / cooling down\n");
            return 0;
        }
        GoStop();
        DanceStop();
        ActionStop();
        GaitHalt();
        ServoMovePose(pose_sit, POSE_MOVE_MS);     // 停下一切动作，坐下准备发射
        face_want = FACE_HAPPY_SIT;
        CoilStartCharge();
        FaceOverride(FACE_ZAP, 0);                 // 雷电警告，直到发射或超时
        DebugPuts("[coil] charging (max 3 s), press ZL to fire\n");
        return 1;
    }
    if (pressed & CTRL_BTN_LT) {
        DebugPuts("[coil] ZL ignored: press L to charge first\n");
    }
    return 0;
}

// 主循环每圈调用：充电超时、冷却计时，以及“盖住”表情到时间换回去
static void
CoilUiManager(void)
{
    CoilManager();
    if (CoilTakeTimeout()) {
        DebugPuts("[coil] no fire within 3 s: charging stopped\n");
        FaceOverride(FACE_ALERT, COIL_ALERT_MS);
    }
    FaceOverrideManager();
}

static void
NormalManager(const RadioInput *in, uint16_t pressed)
{
    if (ActionIsActive()) {
        // 做动作时不走路、不换姿态，做完自动回到站立
        GaitSetCommand(0, 0);
        pressed &= (uint16_t) ~(CTRL_BTN_A | CTRL_BTN_B | CTRL_BTN_X);
    } else {
        GaitSetCommand(in->ly, in->lx);   // 上推前进，右推右转
    }

    if (pressed & CTRL_BTN_RT) {   // ZR：眼睛显示电量
        ShowBattery();
    }

    // R：招手（不出声）
    if (pressed & CTRL_BTN_RB) {
        pressed &= (uint16_t) ~CTRL_BTN_RB;
        if (ActionIsActive()) {
            // 正在做动作，忽略
        } else if (GaitIsActive()) {
            DebugPuts("wave ignored: release the stick first\n");
        } else if (ActionStart(ACTION_WAVE)) {
            DebugPuts("wave\n");
        }
    }

    if (GaitIsActive()) {
        if (pressed & (CTRL_BTN_A | CTRL_BTN_B | CTRL_BTN_X)) {
            DebugPuts("pose ignored: release the stick to stop walking first\n");
        }
        pressed &= (uint16_t) ~(CTRL_BTN_A | CTRL_BTN_B | CTRL_BTN_X);
    }

    if (pressed & CTRL_BTN_A) {
        DoPose(pose_stand, FACE_PLAYFUL_STAND, "BARK", "stand\n");
    }
    if (pressed & CTRL_BTN_B) {
        DoPose(pose_sit, FACE_HAPPY_SIT, "BARK", "sit\n");
    }
    if (pressed & CTRL_BTN_X) {
        DoPose(pose_lie, FACE_SLEEPY_LIE, 0, "lie down\n");
    }
}

static void
AppManager(void)
{
    if (RadioTakeLinkLost()) {
        DebugPuts("link lost: hold position, coilgun off\n");
        ActionStop();
        GaitHalt();
        CoilCancel("link lost");
    }

    uint32_t now = SysMillis();
    if (now - app_t < APP_TICK_MS) {
        return;
    }
    app_t = now;

    if (go_on) {
        if (low_power || cal_mode || now - go_t >= GO_WALK_MS) {
            GoStop();
        } else {
            // 前进四：不管手柄，一直全速往前走（按键事件取走，免得停下以后补执行）
            (void) RadioTakePressed();
            (void) RadioTakeDpadPressed();
            GaitSetCommand(GO_SPEED, 0);
            return;
        }
    }

    if (!RadioLinkOk()) {
        GaitSetCommand(0, 0);
        CoilCancel("link lost");
        return;
    }

    if (held) {
        // 被抱着：手柄只读不执行，放下来以后再说
        (void) RadioTakePressed();
        (void) RadioTakeDpadPressed();
        GaitSetCommand(0, 0);
        return;
    }
    if (low_power) {
        // 电量太低：手柄只读不执行（把按键事件取走，免得恢复后一下子补执行）
        static uint32_t note_t = 0;
        uint16_t p = RadioTakePressed();
        (void) RadioTakeDpadPressed();
        GaitSetCommand(0, 0);
        CoilCancel("battery critical");
        if (p && SysMillis() - note_t >= 2000) {
            note_t = SysMillis();
            DebugPuts("ignored: battery critical, charge first\n");
        }
        return;
    }

    RadioInput in;
    RadioGetInput(&in);
    uint16_t pressed = RadioTakePressed();
    uint8_t dpad = RadioTakeDpadPressed();
    if (pressed || dpad || GaitIsActive()) {
        NoteActivity();
    }

    if (pressed & CTRL_BTN_RS) {   // 按下右摇杆：进入 / 退出学语音模式
        LearnToggle();
        pressed &= (uint16_t) ~CTRL_BTN_RS;
    }
    if (pressed & CTRL_BTN_Y) {
        if (cal_mode) {
            ExitCal();
        } else {
            EnterCal();
        }
        pressed &= (uint16_t) ~CTRL_BTN_Y;
    }

    if (cal_mode) {
        CalManager(&in, pressed, dpad);
    } else {
        if (!CoilHandle(pressed)) {
            NormalManager(&in, pressed);
        }
    }
}

// ======== I2C 扫描和语音识别 ========
static uint8_t voice_ok = 0;
static uint32_t voice_t = 0;

static void
PutHex8(uint8_t v)
{
    static const char hex[] = "0123456789ABCDEF";
    char s[5] = {'0', 'x', hex[v >> 4], hex[v & 0xF], 0};
    DebugPuts(s);
}

static void
I2cScan(void)
{
    DebugPuts("I2C scan:");
    uint8_t n = 0;
    for (uint8_t a = 0x08; a < 0x78; a++) {
        if (I2c1Probe(a)) {
            DebugPuts(" ");
            PutHex8(a);
            n++;
        }
    }
    DebugPuts(n ? "\n" : " none\n");
}

// 语音命令编号：模块自学习的命令词按学习顺序从 5 开始编号。
// 学完一句就对着模块说一次，串口会打印 "voice CMDID=n"，把 n 填到下面。0 = 还没学，不响应。
#define VOICE_STAND   5   // "Stand up, X"   站起来
#define VOICE_SIT     6   // "Sit down, X"   坐下
#define VOICE_LIE     7   // "Lie down, X"   趴下
#define VOICE_GOODBYE 8   // "Goodbye, X"    招手
#define VOICE_HACHIMI 9   // "哈基米南北绿豆"  进入 / 退出哈基米模式（隐藏模式）
#define VOICE_SING    10  // "曼波唱首歌"     哈基米模式里：把曼波波放一遍；正在放时再说一次就停
#define VOICE_M_STAND 11  // "曼波起立"       哈基米模式里的站起，回答 MSTAND.WAV
#define VOICE_M_SIT   12  // "曼波坐下"       哈基米模式里的坐下
#define VOICE_M_LIE   13  // "曼波趴下"       哈基米模式里的趴下，回答 MLIE.WAV
#define VOICE_M_LOVE  14  // "曼波，I love you" 哈基米模式里：放 MLOVE.WAV（12-03 实测 14）
#define VOICE_SING2   15  // "曼波来首歌"，和 VOICE_SING 效果一样
#define VOICE_M_GO    16  // "曼波，前进四"   哈基米模式里：全速往前走 5 s，同时放“我他妈来了”，接着放蓝莲哈直到结束；放的时候再说不会打断
#define VOICE_M_DANCE 18  // "曼波，来跳支舞"  哈基米模式里：放 DANCE.WAV，跟着扭；音乐一停舞就停、站好；跳舞时再说不会打断
#define VOICE_M_DANCE2 19 // "曼波，来跳支舞"（12-03 实测 19）；18 和 19 都算跳舞
#define VOICE_M_WAND  17  // "曼波，expelliarmus" 哈基米模式里：放“阿瓦达啃大瓜”，右前爪挥魔杖（画三个小圈再往前一戳）

// 唤醒词编号：模块出厂的 "Hello Robot" 是 2，自己学的唤醒词是 1（只能学一个），这里学成“曼波在吗”。
// 模块里两个唤醒词一直都有效，没法按模式开关，所以由固件来管：
//   普通模式只认 "Hello Robot" 唤醒后的命令；隐藏模式只认“曼波在吗”唤醒后的命令。
#define VOICE_WAKE_HELLO 2   // "Hello Robot"
#define VOICE_WAKE_MAMBO 1   // “曼波在吗”（隐藏模式的唤醒词，放 HELLO.WAV 回答）

#define HACHIMI_TIMEOUT_MS 180000   // 哈基米模式里 3 分钟没收到隐藏模式的命令（曼波在吗 / 曼波… / 来首歌，曼波）、也没在放歌，自动退出
#define SOUND_VOLUME       128      // 0..256。PAM8302 增益很大，太响或破音就调小（板上的电位器也能调）


// 停止跳舞：舞步立刻停，回到站立（音乐停了舞也马上停，两者同步）
static void
DanceStop(void)
{
    dance_on = 0;
    if (ActionCurrent() == ACTION_DANCE) {
        ActionStop();
        ServoMovePose(pose_stand, POSE_MOVE_MS);
    }
}

static void
HachimiExit(const char *why)
{
    hachimi = 0;
    song_on = 0;
    lanlian_next = 0;
    DanceStop();
    GoStop();
    if (SoundIsPlaying()) {
        SoundStop();
    }
    kao_event_on = 0;
    SetFace(face_want);   // 换回和当前姿态对应的表情
    DebugPuts("[voice] hachimi mode OFF (");
    DebugPuts(why);
    DebugPuts(")\n");
}

// 播放一段声音：SD 卡 DOGX/<name>.WAV（12-03 起所有音效都放 SD 卡，不再占芯片 Flash）。
// name = 0 表示不出声。哈基米模式里喇叭正在放东西时不打断（歌更重要），其他时候新的声音直接盖掉旧的。
static void
PlayClip(const char *name)
{
    if (name == 0 || (hachimi && SoundIsPlaying())) {
        return;
    }
    snoring = 0;
    song_on = 0;
    if (!SdAudioPlay(name)) {
        DebugPuts("[sd] play failed: ");
        DebugPuts(name);
        DebugPuts(".WAV\n");
    }
}

// 急促地叫两声：SD 卡上的 BARK.WAV 连放两遍，中间只隔 40 ms
#define DOUBLE_BARK_GAP 441   // 40 ms × 11025 Hz

static void
DoubleBark(void)
{
    if (hachimi && SoundIsPlaying()) {
        return;
    }
    snoring = 0;
    song_on = 0;
    if (!SdAudioPlayTwice("BARK", DOUBLE_BARK_GAP)) {
        DebugPuts("[sd] play failed: BARK.WAV\n");
    }
}

// 站、坐、趴：手柄按键和语音命令都走这里，舵机、表情、叫声一起换。站和坐叫一声，趴下不叫（之后会打呼噜）
static void
DoPose(const int16_t *pose, FacePose face, const char *clip, const char *msg)
{
    NoteActivity();
    if (held) {
        DebugPuts("pose ignored: being held\n");
        return;
    }
    DebugPuts(msg);
    ServoMovePose(pose, POSE_MOVE_MS);
    if (!(kao_event_on && kao_event == FACE_K_MUSIC)) {
        kao_event_on = 0;   // 换姿态时，“回答”这类事件脸让给姿态的颜文字（唱歌的音符脸保留到歌放完）
    }
    SetFace(face);
    PlayClip(clip);
}

static uint8_t
IsDance(uint8_t id)
{
    return (VOICE_M_DANCE != 0 && id == VOICE_M_DANCE) || (VOICE_M_DANCE2 != 0 && id == VOICE_M_DANCE2);
}

// 隐藏模式的两句话。标定模式以外随时有效（走路、做动作时也能唱）
static uint8_t
VoiceHidden(uint8_t id)
{
    if (VOICE_HACHIMI != 0 && id == VOICE_HACHIMI) {
        if (hachimi) {
            HachimiExit("said again");
        } else {
            hachimi = 1;
            hachimi_t = SysMillis();
            DebugPuts("[voice] hachimi mode ON, wake word is now Mambo\n");
            KaoEvent(FACE_HACHIMI);   // 进入：> < 挤眼，“开”放完换成当前姿态的颜文字
            PlayClip("KAI");   // “开”
        }
        return 1;
    }
    if (VOICE_M_GO != 0 && id == VOICE_M_GO) {
        if (!hachimi) {
            DebugPuts("[voice] go ignored: not in hachimi mode\n");
        } else if ((song_on || lanlian_next) && SoundIsPlaying()) {
            // 正在放音乐：不打断（喇叭里的歌可能被模块听成命令）。想停就说“哈基米南北绿豆”退出哈基米模式
            DebugPuts("[voice] go ignored: music playing\n");
        } else {
            hachimi_t = SysMillis();
            DebugPuts("voice: Mambo full speed ahead\n");
            DanceStop();
            if (ActionIsActive()) {
                ActionStop();   // 正在做别的动作：停下，改成往前走
            }
            go_on = 1;
            go_t = SysMillis();
            GaitSetCommand(GO_SPEED, 0);
            if (SoundIsPlaying()) {
                SoundStop();   // 别的短音效（回答、摸下巴）让路
            }
            snoring = 0;
            song_on = 0;
            KaoEvent(FACE_HACHIMI);   // > < 挤眼：我他妈来了
            if (SdAudioPlay("MAVADA")) {   // 卡里两个文件名放反了：MAVADA.WAV 里其实是“我他妈来了”
                lanlian_next = 1;     // 放完在 HachimiManager 里接着放蓝莲哈
            } else {
                lanlian_next = 0;
                KaoEvent(FACE_K_MUSIC);
                if (SdAudioPlay("LANLIAN")) {
                    song_on = 1;
                } else {
                    DebugPuts("[sd] LANLIAN.WAV play failed (card?)\n");
                    GoStop();   // 没有音乐就不走
                }
            }
        }
        return 1;
    }
    if (IsDance(id) && hachimi && dance_on) {   // 正在跳：不打断，跳完为止
        DebugPuts("[voice] dance ignored: already dancing\n");
        return 1;
    }
    if ((VOICE_SING != 0 && id == VOICE_SING) || (VOICE_SING2 != 0 && id == VOICE_SING2)) {
        if (!hachimi) {
            DebugPuts("[voice] sing ignored: not in hachimi mode\n");
        } else if ((song_on || lanlian_next) && SoundIsPlaying()) {   // 正在放歌：再说一次就停（别的短音效不算）
            hachimi_t = SysMillis();
            lanlian_next = 0;
            GoStop();
            DanceStop();
            SoundStop();
            song_on = 0;
            DebugPuts("[sound] stopped\n");
        } else {
            hachimi_t = SysMillis();
            snoring = 0;
            if (SdAudioPlay("SONG")) {   // 放一遍，不循环
                song_on = 1;
                KaoEvent(FACE_K_MUSIC);   // ^ ^ + 音符
                DebugPuts("[sound] playing Mambo song (SONG.WAV)\n");
            } else {
                DebugPuts("[sd] play failed: SONG.WAV\n");
            }
        }
        return 1;
    }
    return 0;
}

// 语音命令对应的动作。姿态命令在走路、做动作、标定时不响应，和手柄按键的规则一样
static void
VoiceCommand(uint8_t id)
{
    NoteActivity();
    if (CoilIsCharging()) {
        DebugPuts("[voice] ignored: coilgun charging\n");
        return;
    }

    // 唤醒词本身：记下来；隐藏模式里听到“曼波在吗”就放回答的音频
    if (id == VOICE_WAKE_HELLO || id == VOICE_WAKE_MAMBO) {
        last_wake = id;
        if (id == VOICE_WAKE_MAMBO) {
            if (hachimi) {
                hachimi_t = SysMillis();
                DebugPuts("[voice] Mambo? -> reply\n");
                PlayClip("HELLO");   // 对“曼波在吗”的回答
                KaoEvent(FACE_K_MEH);                     // = = 无语脸
            } else {
                DebugPuts("[voice] Mambo ignored: not in hidden mode\n");
            }
        } else if (!hachimi && !held) {
            DoubleBark();   // 普通模式用 "Hello Robot" 叫它：急促地叫两声回应
        }
        return;
    }
    // 命令：要用当前模式对应的唤醒词唤醒过才算
    if (last_wake != (hachimi ? VOICE_WAKE_MAMBO : VOICE_WAKE_HELLO)) {
        DebugPuts(hachimi ? "voice ignored: in hidden mode, wake with Mambo first\n"
                          : "voice ignored: wake with Hello Robot first\n");
        return;
    }
    if (cal_mode) {
        DebugPuts("voice ignored: calibration mode\n");
        return;
    }
    if (low_power) {
        DebugPuts("voice ignored: battery critical, charge first\n");
        return;
    }
    if (VoiceHidden(id)) {
        return;
    }
    if (GaitIsActive() || ActionIsActive()) {
        DebugPuts("voice ignored: busy\n");
        return;
    }
    if (hachimi) {
        // 哈基米模式：只认“曼波”开头的三个姿态命令，回答用各自的音频（正在放曼波波时不打断歌，只做动作）
        hachimi_t = SysMillis();
        if (VOICE_M_STAND != 0 && id == VOICE_M_STAND) {
            DoPose(pose_stand, FACE_PLAYFUL_STAND, "MSTAND", "voice: Mambo stand\n");
        } else if (VOICE_M_SIT != 0 && id == VOICE_M_SIT) {
            DoPose(pose_sit, FACE_HAPPY_SIT, "MSIT", "voice: Mambo sit\n");
        } else if (VOICE_M_LIE != 0 && id == VOICE_M_LIE) {
            DoPose(pose_lie, FACE_SLEEPY_LIE, "MLIE", "voice: Mambo lie down\n");
        } else if (VOICE_M_LOVE != 0 && id == VOICE_M_LOVE) {
            DebugPuts("voice: Mambo I love you\n");
            if (!(song_on && SoundIsPlaying())) {
                snoring = 0;
                song_on = 0;
                KaoEvent(FACE_K_HEART);   // ♡ ♡
                if (!SdAudioPlay("MLOVE")) {
                    DebugPuts("[sd] MLOVE.WAV play failed (card?)\n");
                }
            }
        } else if (IsDance(id)) {
            DebugPuts("voice: Mambo dance\n");
            snoring = 0;
            lanlian_next = 0;
            if (SdAudioPlay("DANCE")) {   // 会打断正在放的别的声音
                song_on = 1;
                dance_on = 1;
                KaoEvent(FACE_K_MUSIC);   // ^ ^ + 音符
                ActionStart(ACTION_DANCE);
            } else {
                DebugPuts("[sd] play failed: DANCE.WAV\n");
            }
        } else if (VOICE_M_WAND != 0 && id == VOICE_M_WAND) {
            DebugPuts("voice: Mambo expelliarmus\n");
            if (ActionStart(ACTION_WAND)) {
                KaoEvent(FACE_K_ROUND);   // ◕ ◕ 瞪圆眼睛施咒
                PlayClip("MGO");   // 阿瓦达啃大瓜（卡里 MGO.WAV 里其实是这段；正在放歌时不打断，只挥魔杖）
            }
        } else {
            DebugPuts("voice ignored: not a hidden-mode command\n");
        }
        return;
    }
    if (VOICE_STAND != 0 && id == VOICE_STAND) {
        DoPose(pose_stand, FACE_PLAYFUL_STAND, "BARK", "voice: stand\n");
    } else if (VOICE_SIT != 0 && id == VOICE_SIT) {
        DoPose(pose_sit, FACE_HAPPY_SIT, "BARK", "voice: sit\n");
    } else if (VOICE_LIE != 0 && id == VOICE_LIE) {
        DoPose(pose_lie, FACE_SLEEPY_LIE, 0, "voice: lie down\n");
    } else if (VOICE_GOODBYE != 0 && id == VOICE_GOODBYE) {
        DebugPuts("voice: goodbye\n");
        ActionStart(ACTION_WAVE);   // 招手：身体后坐，左前腿抬起挥三下，做完回到站立
    }
}

// 放歌结束、哈基米模式超时
static void
HachimiManager(void)
{
    static uint8_t was_playing = 0;
    uint8_t now_playing = SoundIsPlaying();
    if (was_playing && !now_playing) {
        SoundStats st;
        SoundGetStats(&st);
        DebugPuts("[sound] done, late=");
        DebugPutInt((int32_t) st.late);
        DebugPuts("\n");
        hachimi_t = SysMillis();
        song_on = 0;
        DanceStop();   // 音乐放完（或被打断）：舞马上停，站好
        if (lanlian_next) {   // 曼波，前进四：“我他妈来了”放完，接着放蓝莲哈
            lanlian_next = 0;
            if (hachimi && SdAudioPlay("LANLIAN")) {
                song_on = 1;
                now_playing = 1;
                KaoEvent(FACE_K_MUSIC);   // ^ ^ + 音符
                DebugPuts("[sound] playing LANLIAN.WAV from SD\n");
            } else if (hachimi) {
                DebugPuts("[sd] LANLIAN.WAV play failed (card?)\n");
            }
        }
        if (!now_playing) {
            GoStop();   // 蓝莲哈放完（或被打断）：停下站好
        }
    }
    was_playing = now_playing;
    if (dance_on && now_playing && !ActionIsActive()) {
        hachimi_t = SysMillis();
        ActionStart(ACTION_DANCE);   // 音乐还没完：再跳一遍
    }
    if (hachimi && !now_playing && SysMillis() - hachimi_t >= HACHIMI_TIMEOUT_MS) {
        HachimiExit("timeout");
    }
}

// 每 300 ms 读一次命令编号（和 DFRobot 例程一样，读得太快会干扰模块的其他功能）。
// 只在编号“新出现”时算一次命令：上次读到 0 或别的编号，这次读到非 0。
// 这样即使模块的编号寄存器读完不清零，同一句话也只触发一次。
// ======== 学语音模式 ========
// 串口终端里敲 L（或者按手柄的右摇杆）进入 / 退出。进入后：
//   模块音量调大（听得清学习提示），平时滚屏的状态行、表情、步态等输出全部不显示；
//   每学会一条，就“Hello Robot”唤醒后把它说一遍，串口打印一行：编号 + 固件里对应的命令；
//   语音只打印不执行动作。退出时打印这次听到的所有编号的汇总，然后恢复正常输出。
static uint32_t learn_seen = 0;   // 这次学习里听到过的编号（第 n 位 = 编号 n）

static const char *
VoiceName(uint8_t id)
{
    switch (id) {
    case 1: return "Mambo zai ma (hidden-mode wake word)";
    case 2: return "Hello Robot (normal wake word)";
    case 5: return "Stand up X";
    case 6: return "Sit down X";
    case 7: return "Lie down X";
    case 8: return "Goodbye X";
    case 9: return "Hachimi nanbei lvdou (hidden mode on / off)";
    case 10: return "Mambo chang shou ge (song)";
    case 11: return "Mambo qi li (stand)";
    case 12: return "Mambo zuo xia (sit)";
    case 13: return "Mambo pa xia (lie down)";
    case 14: return "Mambo, I love you";
    case 15: return "Mambo lai shou ge (song)";
    case 18: return "Mambo, lai tiao zhi wu (dance)";
    case 19: return "Mambo, lai tiao zhi wu (dance)";
    case 16: return "Mambo, qian jin si (MGO + LANLIAN)";
    case 17: return "Mambo, expelliarmus (wand)";
    default: return id <= 21 ? "learned command, NOT used in firmware yet" : "built-in fixed command";
    }
}

static void
LearnReport(uint8_t id)
{
    if (id < 32) {
        learn_seen |= 1UL << id;
    }
    DebugSetMute(0);
    DebugPuts("[learn] CMDID ");
    DebugPutInt(id);
    DebugPuts(" = ");
    DebugPuts(VoiceName(id));
    DebugPuts("\n");
    DebugSetMute(1);
}

static void
LearnToggle(void)
{
    if (!learn_mode) {
        learn_mode = 1;
        learn_seen = 0;
        if (voice_ok) {
            Sen0539Init(VOICE_LEARN_VOLUME, 0, 20);   // 学的时候音量最大
        }
        DebugPuts("\n===== VOICE LEARNING MODE =====\n"
                  "Status output is hidden. Voice commands only print, no actions.\n"
                  "After learning each command: say \"Hello Robot\", then say it once.\n"
                  "Press L in this terminal (or the right stick button) to finish.\n\n");
        DebugSetMute(1);
    } else {
        learn_mode = 0;
        DebugSetMute(0);
        if (voice_ok) {
            Sen0539Init(VOICE_VOLUME, 0, 20);
        }
        DebugPuts("\n===== LEARNING DONE, IDs heard: =====\n");
        if (learn_seen == 0) {
            DebugPuts("  (none)\n");
        }
        for (uint8_t i = 0; i < 32; i++) {
            if (learn_seen & (1UL << i)) {
                DebugPuts("  ");
                DebugPutInt(i);
                DebugPuts(" = ");
                DebugPuts(VoiceName(i));
                DebugPuts("\n");
            }
        }
        DebugPuts("Normal output resumed.\n\n");
    }
}

// 串口终端里敲 L / l：进入或退出学语音模式
static void
SerialKeyManager(void)
{
    uint8_t c;
    while (DebugGetc(&c)) {
        if (c == 'L' || c == 'l') {
            LearnToggle();
        }
    }
}

#define VOICE_POLL_MS 300

static void
VoiceManager(void)
{
    static uint8_t last_id = 0;

    if (!voice_ok) {
        // 开机时没找到模块：语音模块自己上电启动要一两秒，整机一起上电时 NUCLEO 可能比它先扫描。
        // 所以每秒再试一次，找到了就接着用；一直找不到就是接线 / 供电 / 拨码开关的问题。
        static uint32_t retry_t = 0;
        static uint8_t tries = 0;
        if (SysMillis() - retry_t >= 1000) {
            retry_t = SysMillis();
            voice_ok = Sen0539Init(VOICE_TRAIN_MODE ? VOICE_LEARN_VOLUME : VOICE_VOLUME, 0, 20);
            if (voice_ok) {
                DebugPuts("SEN0539 found (late start), say \"Hello Robot\"\n");
            } else if (++tries == 10) {
                DebugPuts("[voice] SEN0539 still not found after 10 s: check + / - power, C->PB8, D->PB9, switch on I2C\n");
            }
        }
        return;
    }
    if (SysMillis() - voice_t < VOICE_POLL_MS) {
        return;
    }
    voice_t = SysMillis();

    uint8_t id = 0;
    if (!Sen0539ReadCmdId(&id)) {
        static uint32_t fail_t = 0;
        if (SysMillis() - fail_t >= 2000) {   // 读失败时最多每 2 秒报一次
            fail_t = SysMillis();
            DebugPuts("[voice] I2C read failed\n");
        }
        return;
    }
    if (id != 0 && id != last_id) {
        DebugPuts("voice CMDID=");
        DebugPutInt(id);
        DebugPuts("\n");
        if (learn_mode) {
            LearnReport(id);
        } else if (!VOICE_TRAIN_MODE) {
            VoiceCommand(id);
        }
    }
    last_id = id;
}

// 每 2 秒的状态行（link、ok、gait、FL_HIP...）。测语音时先关掉，免得刷屏；改成 1 重新打开。
// 标定模式的输出和事件提示（wave、link lost、voice CMDID 等）不受影响。
#define STATUS_REPORT_ENABLE 1

// 开机时打印上一次复位的原因，然后清掉标志。
// BOR = 电压掉到欠压阈值以下（供电被拉垮）；PIN = 复位键或 ST-LINK；IWDG/WWDG = 看门狗；SW = 软件复位
// 步态状态一变化就打印（idle / to_stand / walk）
static void
GaitTrace(void)
{
    static const char *last = 0;
    const char *now = GaitStateName();
    if (now != last) {
        last = now;
        DebugPuts("[gait] ");
        DebugPuts(now);
        DebugPuts(" t=");
        DebugPutInt((int32_t) SysMillis());
        DebugPuts("\n");
    }
}

// 行走、招手这些不是按键直接设的姿态，按状态变化换表情：
// 开始走 = 好奇；开始招手 = 开心；开始摇尾巴 = 爱心；动作做完回到站立 = 好奇
static void
FaceFollow(void)
{
    static uint8_t was_walk = 0;
    static uint8_t was_action = 0;
    uint8_t walk = GaitIsActive();
    uint8_t action = ActionIsActive();
    if (walk && !was_walk) {
        SetFace(FACE_PLAYFUL_STAND);
    }
    if (action && !was_action) {
        SetFace(ActionCurrent() == ACTION_WAG ? FACE_LOVE : FACE_HAPPY_SIT);
    }
    if (!action && was_action) {
        SetFace(FACE_PLAYFUL_STAND);
    }
    was_walk = walk;
    was_action = action;
}

// 闲着随机叫：最近 15 s 没有任何命令、不在睡觉、不在走路做动作、喇叭空着，就每隔 20 到 45 s（随机）叫一声。
// 趴着睡觉时不叫（那时在打呼噜）；标定、低电量、哈基米模式时也不叫。
#define IDLE_BARK_ENABLE 0      // 1 = 闲着时随机叫；0 = 关掉（12-03 关掉）
#define IDLE_QUIET_MS    15000
#define IDLE_BARK_MIN_MS 20000
#define IDLE_BARK_MAX_MS 45000

static uint32_t
Rand(void)
{
    static uint32_t x = 0;
    if (x == 0) {
        x = DWT->CYCCNT | 1U;   // 第一次用开机后的时钟周期数当种子，每次开机都不一样
    }
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return x;
}

static void
IdleBarkManager(void)
{
    static uint32_t next_t = 0;
    static uint8_t armed = 0;
    if (!IDLE_BARK_ENABLE) {
        return;
    }
    uint32_t now = SysMillis();
    uint8_t idle = !cal_mode && !low_power && !hachimi && !held && !GaitIsActive() && !ActionIsActive() &&
                   FaceGetPose() != FACE_SLEEPY_LIE && now - last_cmd_t >= IDLE_QUIET_MS;
    if (!idle) {
        armed = 0;
        return;
    }
    if (!armed) {
        armed = 1;
        next_t = now + IDLE_BARK_MIN_MS + Rand() % (IDLE_BARK_MAX_MS - IDLE_BARK_MIN_MS);
        return;
    }
    if ((int32_t) (now - next_t) < 0 || SoundIsPlaying()) {
        return;
    }
    DebugPuts("[sound] idle bark\n");
    PlayClip("BARK");
    next_t = now + IDLE_BARK_MIN_MS + Rand() % (IDLE_BARK_MAX_MS - IDLE_BARK_MIN_MS);
}

// ======== 抱起来模式（IMU）========
// 普通模式下（哈基米模式不生效），机器人自己没在动的时候，IMU 发现被拿起来 → 表情变紧张、四条腿在空中乱划；
// 抱到肩膀上（身体竖起来超过 55°）→ 后腿伸直、前爪弯起来勾住肩膀，不再乱划，表情放松（笑眼）；
// 放回地上、放平、不动 → 站起来，恢复正常。
//
// 判断都用加速度的大小 |a|、角速度最大的一轴、以及“身体倾斜”（a_z / |a|，平放时约 1）：
//   拿起来：|a| 偏离 1 g 超过 HELD_ACC_DEV_MG，或者角速度超过 HELD_GYRO_DD，或者倾斜比静止时多出约 30°，连续 2 次（100 ms）
//   放下来：划腿时一放平 0.25 s（或者脚碰桌面震一下）就马上停腿、四条腿放下站好；
//           然后 |a| 接近 1 g、几乎不转、倾斜小于 15°，持续 0.4 s，就确认放下了，表情恢复。大约 1 s 内完成
//           （抱在手里平着的时候也会停一下腿，手一晃就接着划）
// 自己的舵机在动时机身会晃，所以只在走路、做动作、换姿态都结束 HELD_QUIET_MS 以后才检测“拿起来”。
// 阈值是估的，误触发就调大 HELD_ACC_DEV_MG / HELD_GYRO_DD，抱起来没反应就调小。
#define HELD_ENABLE        1
#define HELD_PERIOD_MS     50      // 和 IMU 读数周期一样
#define HELD_QUIET_MS      400
#define HELD_ACC_DEV_MG    250     // 12-02 放宽：180 → 250
#define HELD_GYRO_DD       500     // 50 dps（0.1 dps 单位），12-02 放宽：40 → 50
#define HELD_TILT_PICK     181     // 倾斜比静止时多出约 35°（cos 千分比差 181）算被拿起来，12-02 放宽：30° → 35°
#define HELD_COS_FLAT      966     // cos 15°，放下判断要求倾斜小于 15°
#define HELD_COS_SHOULDER  574     // cos 55°，倾斜超过 55° 算趴在肩膀上
#define HELD_COS_UNSHOULDER 766    // cos 40°，倾斜回到 40° 以内算离开肩膀
#define HELD_SHOULDER_MS   150     // 竖起来超过 55° 持续这么久就切到趴肩膀（12-02：500 → 150 ms，切得更快）
#define HELD_UNSHOULDER_MS 400     // 放平到 40° 以内持续这么久才离开肩膀（免得来回跳）
#define HELD_FLAT_MS       250     // 划腿时身体放平这么久，就当作可能被放回地上了：马上停腿站好
#define HELD_LAND_MG       300     // 放平的同时 |a| 偏离 1 g 超过这么多（脚碰到桌面那一下），立刻停腿
#define HELD_GRACE_MS      1000    // 每次开始划腿后至少划这么久，才看“放平”（落地震动不受限制）
#define HELD_STILL_MS      400     // 腿放下以后，不动这么久就确认放下了，恢复正常
#define HELD_BOOT_MS       10000   // 开机后这么久之内不检测“拿起来”（刚上电舵机归位、手还在摆弄它）
#define HELD_CALM_MS       5000    // 紧张时摸下巴安抚以后，这么久之内不会再进入紧张状态
#define PADDLE_STEP_MS     300     // 划一下的时间
#define PADDLE_BURST_MS    2000    // 连续划 2 s
#define PADDLE_PAUSE_MS    1200    // 停 1.2 s（腿自然垂下），这时候检查是不是被放回地上了
#define PADDLE_HIP         300     // 划水时髋前后摆 ±30°
#define PADDLE_KNEE        400     // 往前划的那条腿膝收 40°

// 趴在肩膀上：前髋往前伸、前膝往里弯（爪子勾住肩膀）；后髋往后、后膝伸直（小腿和大腿成一条线）
static const int16_t pose_shoulder[SERVO_LEG_COUNT] = {300, -300, 300, -300, -300, 900, -300, 900};

typedef enum { HELD_NONE = 0, HELD_PADDLE, HELD_PAUSE, HELD_SHOULDER } HeldState;

static void
HeldExit(const char *why)
{
    held = 0;
    ServoMovePose(pose_stand, POSE_MOVE_MS);
    SetFace(FACE_PLAYFUL_STAND);
    NoteActivity();
    DebugPuts("[held] ");
    DebugPuts(why);
    DebugPuts(", stand\n");
}

static void
HeldManager(void)
{
    static HeldState st = HELD_NONE;
    static uint32_t tick_t = 0, state_t = 0, quiet_t = 0, step_t = 0, still_t = 0, tilt_t = 0, flat_t = 0;
    static uint8_t trig = 0, phase = 0, base_ok = 0;
    static int32_t base_cos = 1000;   // 静止时的倾斜（坐着时身体本来就是斜的，所以看相对变化）
    static uint32_t calm_until = 0;    // 摸下巴安抚以后，到这个时间之前不检测“拿起来”
    uint32_t now = SysMillis();

    if (!HELD_ENABLE || hachimi || cal_mode || low_power || CoilGetState() != COIL_IDLE) {
        if (held) {
            st = HELD_NONE;
            HeldExit("mode changed");
        }
        quiet_t = now;
        return;
    }
    if (now < HELD_BOOT_MS) {   // 开机头 10 s 不检测
        quiet_t = now;
        return;
    }
    if (held_release) {   // 紧张时被摸了下巴：停腿、站好、表情恢复，5 s 内不再检测“拿起来”
        held_release = 0;
        if (held && st != HELD_SHOULDER) {
            st = HELD_NONE;
            base_ok = 0;
            trig = 0;
            calm_until = now + HELD_CALM_MS;
            HeldExit("calmed by chin touch");
            return;
        }
    }
    if (now - tick_t < HELD_PERIOD_MS) {
        return;
    }
    tick_t = now;

    ImuData im;
    ImuGet(&im);
    if (!im.ok) {
        return;
    }
    float amag = sqrtf((float) im.ax_mg * im.ax_mg + (float) im.ay_mg * im.ay_mg + (float) im.az_mg * im.az_mg);
    int32_t dev = (int32_t) amag - 1000;
    if (dev < 0) {
        dev = -dev;
    }
    int32_t gmax = im.gx_dd < 0 ? -im.gx_dd : im.gx_dd;
    int32_t gy = im.gy_dd < 0 ? -im.gy_dd : im.gy_dd;
    int32_t gz = im.gz_dd < 0 ? -im.gz_dd : im.gz_dd;
    if (gy > gmax) {
        gmax = gy;
    }
    if (gz > gmax) {
        gmax = gz;
    }
    int32_t cosr = (amag > 100.0f) ? (int32_t) (im.az_mg * 1000.0f / amag) : 1000;   // 平放约 1000，竖起来接近 0

    switch (st) {
    case HELD_NONE: {
        if (GaitIsActive() || ActionIsActive() || ServoAnyLegBusy()) {
            quiet_t = now;
            trig = 0;
            base_ok = 0;
            return;
        }
        if (now - quiet_t < HELD_QUIET_MS || (int32_t) (now - calm_until) < 0) {
            trig = 0;
            base_ok = 0;   // 安抚期过了以后重新记一次静止时的倾斜（可能还在手里）
            return;
        }
        if (!base_ok) {
            base_ok = 1;
            base_cos = cosr;   // 记下站 / 坐 / 趴稳以后身体本来的倾斜
            return;
        }
        uint8_t moving = dev > HELD_ACC_DEV_MG || gmax > HELD_GYRO_DD || cosr < base_cos - HELD_TILT_PICK;
        trig = moving ? (uint8_t) (trig + 1) : 0;
        if (trig >= 2) {
            trig = 0;
            held = 1;
            st = HELD_PADDLE;
            state_t = now;
            step_t = 0;
            tilt_t = 0;
            SetFace(FACE_NERVOUS);
            NoteActivity();
            DebugPuts("[held] picked up: |a|=");
            DebugPutInt((int32_t) amag);
            DebugPuts("mg gmax=");
            DebugPutDeci(gmax);
            DebugPuts("dps cos=");
            DebugPutInt(cosr);
            DebugPuts("\n");
        }
        return;
    }

    case HELD_PADDLE:
    case HELD_PAUSE:
        // 竖起来超过 55° 持续 0.15 s：趴在肩膀上
        if (cosr < HELD_COS_SHOULDER) {
            if (tilt_t == 0) {
                tilt_t = now;
            } else if (now - tilt_t >= HELD_SHOULDER_MS) {
                st = HELD_SHOULDER;
                tilt_t = 0;
                ServoMovePose(pose_shoulder, 300);
                SetFace(FACE_HAPPY_SIT);   // 趴在肩膀上就放松了：弯弯的笑眼 + 腮红
                DebugPuts("[held] on shoulder: hind legs straight, front paws hooked, relaxed face\n");
                return;
            }
        } else {
            tilt_t = 0;
        }

        if (st == HELD_PADDLE) {
            // 一放平（或者碰到桌面震一下）就马上停止划腿、腿放下站好，再确认是不是真的放回地上了，
            // 免得在桌上一边划一边乱走
            uint8_t flat = cosr > HELD_COS_FLAT;
            if (flat && dev > HELD_LAND_MG) {
                flat_t = now - HELD_FLAT_MS;   // 落地的那一下震动：立刻停
            } else if (!flat || dev > 150) {
                flat_t = 0;
            } else if (flat_t == 0 && now - state_t >= HELD_GRACE_MS) {
                flat_t = now;   // 刚开始划的头 1 s 不看“放平”，不然抱在手里平着时腿几乎不划
            }
            if (flat_t != 0 && now - flat_t >= HELD_FLAT_MS) {
                flat_t = 0;
                st = HELD_PAUSE;
                state_t = now;
                still_t = 0;
                ServoMovePose(pose_stand, 250);   // 四条腿马上放下站好
                return;
            }
            if (now - state_t >= PADDLE_BURST_MS) {
                st = HELD_PAUSE;
                state_t = now;
                still_t = 0;
                ServoMovePose(pose_stand, 300);   // 腿垂下来歇一下
                return;
            }
            if (step_t == 0 || now - step_t >= PADDLE_STEP_MS) {
                // 对角两条腿一组：一组往前划（髋往前、膝收起），另一组往后蹬（髋往后、膝伸直），交替
                step_t = now;
                phase ^= 1U;
                int16_t a = phase ? PADDLE_HIP : -PADDLE_HIP;
                int16_t ka = phase ? PADDLE_KNEE : 0;
                int16_t kb = phase ? 0 : PADDLE_KNEE;
                const int16_t p[SERVO_LEG_COUNT] = {a, ka, (int16_t) -a, kb, (int16_t) -a, kb, a, ka};
                ServoMovePose(p, PADDLE_STEP_MS - 20);
            }
            return;
        }

        // HELD_PAUSE：腿停了，看看是不是已经放回地上
        if (now - state_t >= 250 && !ServoAnyLegBusy()) {
            uint8_t still = dev < 60 && gmax < 60 && cosr > HELD_COS_FLAT;
            if (!still) {
                still_t = 0;
            } else if (still_t == 0) {
                still_t = now;
            } else if (now - still_t >= HELD_STILL_MS) {
                st = HELD_NONE;
                quiet_t = now;
                base_ok = 0;
                HeldExit("put down");
                return;
            }
        }
        if (now - state_t >= PADDLE_PAUSE_MS) {
            st = HELD_PADDLE;
            state_t = now;
            step_t = 0;
        }
        return;

    case HELD_SHOULDER:
        // 身体放平到 40° 以内持续 0.4 s：离开肩膀，回到划腿
        if (cosr > HELD_COS_UNSHOULDER) {
            if (tilt_t == 0) {
                tilt_t = now;
            } else if (now - tilt_t >= HELD_UNSHOULDER_MS) {
                st = HELD_PADDLE;
                state_t = now;
                step_t = 0;
                tilt_t = 0;
                SetFace(FACE_NERVOUS);     // 离开肩膀又紧张起来
                DebugPuts("[held] off shoulder\n");
            }
        } else {
            tilt_t = 0;
        }
        return;
    }
}

// 打呼噜：趴着睡觉（困表情）时，先等 2.5 s，然后循环放呼噜声，每两段之间停 3 秒。
// 一换姿态、走路、做动作、被摸、放歌，或者电量低（省电），就停。SD 卡没挂上时什么都不做。
#define SNORE_DELAY_MS 2500   // 趴下后多久开始打呼噜
#define SNORE_GAP_MS   3000   // 放完一段呼噜停 3 s 再放下一段

static void
SnoreManager(void)
{
    static uint32_t idle_since = 0;
    static uint8_t was_sleepy = 0;
    uint8_t sleepy = (FaceGetPose() == FACE_SLEEPY_LIE) && !low_power && !cal_mode && !GaitIsActive() &&
                     !ActionIsActive() && !hachimi && SdAudioReady();
    uint32_t now = SysMillis();

    if (!sleepy) {
        if (snoring && SoundIsPlaying()) {
            SoundStop();
            DebugPuts("[sound] snoring stopped\n");
        }
        snoring = 0;
        was_sleepy = 0;
        return;
    }
    if (!was_sleepy) {
        was_sleepy = 1;
        idle_since = now - SNORE_GAP_MS + SNORE_DELAY_MS;   // 第一次多等一会儿
    }
    if (SoundIsPlaying()) {
        idle_since = now;
        return;
    }
    if (now - idle_since >= SNORE_GAP_MS) {
        if (!snoring) {
            DebugPuts("[sound] snoring\n");
        }
        SdAudioPlay("PURR");
        snoring = 1;
    }
}

// 低电量保护：CRITICAL 连续 3 秒（走路时电压会瞬间下跌，不能一掉就算）→ 停下、趴下、困表情、不接受动作命令。
// 趴下休息时电压会回升一点，所以不在 LOW 时恢复，要充电回到 ok（每节约 3.5 V 以上）才恢复。
#define LOW_POWER_CONFIRM_MS 3000

static void
LowPowerManager(void)
{
    static uint32_t critical_since = 0;
    static uint8_t counting = 0;
    BattState s = BatteryState();

    if (!low_power) {
        if (s != BATT_CRITICAL) {
            counting = 0;
            return;
        }
        if (!counting) {
            counting = 1;
            critical_since = SysMillis();
            return;
        }
        if (SysMillis() - critical_since < LOW_POWER_CONFIRM_MS) {
            return;
        }
        low_power = 1;
        counting = 0;
        cal_mode = 0;
        ActionStop();
        GaitHalt();
        CoilCancel("battery critical");
        if (SoundIsPlaying()) {
            SoundStop();
        }
        hachimi = 0;
        ServoMovePose(pose_lie, POSE_MOVE_MS);
        SetFace(FACE_SLEEPY_LIE);
        DebugPuts("[battery] CRITICAL: lying down, all motion commands disabled until charged\n");
        return;
    }

    if (s == BATT_OK) {
        low_power = 0;
        DebugPuts("[battery] recovered, commands enabled again\n");
    }
}

// 电池状态变化时打印；LOW / CRITICAL 时每 30 秒提醒一次
static void
BatteryTrace(void)
{
    static BattState last = BATT_NONE;
    static uint32_t warn_t = 0;
    BattState s = BatteryState();
    uint8_t changed = (s != last);
    uint8_t remind = (s == BATT_LOW || s == BATT_CRITICAL) && SysMillis() - warn_t >= 30000;
    if (changed || remind) {
        last = s;
        warn_t = SysMillis();
        DebugPuts("[battery] ");
        DebugPuts(BatteryStateName());
        DebugPuts(" ");
        DebugPutDeci(BatteryMillivolts() / 100);
        DebugPuts(" V ");
        DebugPutInt(BatteryPercent());
        DebugPuts("%");
        if (s == BATT_CRITICAL) {
            DebugPuts("  -> stop and charge now");
        }
        DebugPuts("\n");
    }
}

// 屏幕初始化状态一变化就打印
static void
FaceTrace(void)
{
    static int last = -2;
    int now = FaceAppDisplayStatus();
    if (now != last) {
        last = now;
        DebugPuts(now == 1 ? "[face] LCD init done (no read-back, check the screens)" : now < 0 ? "[face] LCD SPI timeout, face stopped" : "[face] LCD starting");
        DebugPuts(" t=");
        DebugPutInt((int32_t) SysMillis());
        DebugPuts("\n");
    }
}

// 屏幕接线测试：每 3 秒换一根线拉高到 3.3 V，其余为 0 V。万用表黑笔接 GND，红笔逐个碰屏幕的排针，
// 只有串口提示的那一根应该是 3.3 V。永不返回（舵机保持当前姿态，PWM 是硬件输出）。
static void
FacePinTest(void)
{
    DebugPuts("[face] PIN TEST: one line high (3.3 V) at a time, 3 s each. Measure at the screen pins.\n");
    int which = 0;
    uint32_t t = SysMillis();
    DebugPuts("[pin] HIGH: ");
    DebugPuts(FaceLcdPinTest(which));
    DebugPuts("\n");
    while (1) {
        ServoManager();
        if (SysMillis() - t >= 3000) {
            t = SysMillis();
            which = (which + 1) % 6;
            DebugPuts("[pin] HIGH: ");
            DebugPuts(FaceLcdPinTest(which));
            DebugPuts("\n");
        }
    }
}

static void
PrintResetCause(void)
{
    uint32_t csr = RCC->CSR;
    DebugPuts("[reset] cause:");
    if (csr & RCC_CSR_BORRSTF) {
        DebugPuts(" BOR(power-on/brown-out)");
    }
    if (csr & RCC_CSR_PINRSTF) {
        DebugPuts(" PIN(NRST)");
    }
    if (csr & RCC_CSR_SFTRSTF) {
        DebugPuts(" SW");
    }
    if (csr & RCC_CSR_IWDGRSTF) {
        DebugPuts(" IWDG");
    }
    if (csr & RCC_CSR_WWDGRSTF) {
        DebugPuts(" WWDG");
    }
    if (csr & RCC_CSR_LPWRRSTF) {
        DebugPuts(" LPWR");
    }
    if (csr & RCC_CSR_OBLRSTF) {
        DebugPuts(" OBL");
    }
    DebugPuts("\n");
    RCC->CSR |= RCC_CSR_RMVF;
}

// 触摸：HW-139（TTP223）的 SIG 接 PC0，装在下巴上，摸着 = 高电平。去抖 30 ms，摸一下触发一次 Pet()。
// HW-139 上电时会校准，上电那一刻手不要放在触摸片上。
#define TOUCH_DEBOUNCE_MS 30

// 摸下巴：爱心眼 + 开心的 yip 叫声 + 摇尾巴（扭屁股），做完回到站立。
// 走路、做动作时只叫一声不动；标定模式和低电量时不响应。
static void
Pet(void)
{
    NoteActivity();
    if (cal_mode || low_power || CoilIsCharging()) {
        DebugPuts("[touch] pet ignored: calibration / battery critical / coilgun charging\n");
        return;
    }
    if (hachimi) {
        PlayClip("MPET");   // 哈基米模式摸下巴用自己的音频
    } else {
        PlayClip("HAPPY");
    }
    if (held && FaceGetPose() == FACE_NERVOUS) {
        held_release = 1;   // 紧张划腿时摸下巴：安抚下来，HeldManager 里停腿站好，5 s 内不再紧张
        DebugPuts("[touch] pet: calm down\n");
        return;
    }
    if (held || GaitIsActive() || ActionIsActive()) {
        DebugPuts("[touch] pet: busy / held, sound only\n");
        return;
    }
    if (ActionStart(ACTION_WAG)) {
        SetFace(FACE_LOVE);
        DebugPuts("[touch] pet: wag\n");
    }
}

static uint32_t touch_count = 0;

static void
TouchInit(void)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOCEN;
    GPIOC->MODER &= ~(3UL << (2 * 0));                                  // PC0 输入
    GPIOC->PUPDR = (GPIOC->PUPDR & ~(3UL << (2 * 0))) | (2UL << (2 * 0)); // 下拉：没接模块时读到 0
}

static void
TouchManager(void)
{
    static uint8_t stable = 0;
    static uint8_t raw_last = 0;
    static uint32_t change_t = 0;
    uint32_t now = SysMillis();
    uint8_t raw = (GPIOC->IDR & (1UL << 0)) ? 1 : 0;
    if (raw != raw_last) {
        raw_last = raw;
        change_t = now;
        return;
    }
    if (raw == stable || now - change_t < TOUCH_DEBOUNCE_MS) {
        return;
    }
    stable = raw;
    if (stable) {
        touch_count++;
        Pet();
    }
    DebugPuts(stable ? "[touch] touched #" : "[touch] released #");
    DebugPutInt((int32_t) touch_count);
    DebugPuts(" t=");
    DebugPutInt((int32_t) now);
    DebugPuts("\n");
}

static void
ReportManager(void)
{
    uint32_t now = SysMillis();
    if (cal_mode) {
        if (now - report_t >= CAL_REPORT_MS) {
            report_t = now;
            PrintCalLine();
        }
        return;
    }
    if (!STATUS_REPORT_ENABLE) {
        return;
    }
    if (now - report_t < STATUS_REPORT_MS) {
        return;
    }
    report_t = now;

    RadioStats st;
    RadioInput in;
    RadioGetStats(&st);
    RadioGetInput(&in);
    DebugPuts("[status] link=");
    DebugPutInt(RadioLinkOk());
    DebugPuts(" ok=");
    DebugPutInt((int32_t) st.ok);
    DebugPuts(" bad=");
    DebugPutInt((int32_t) st.bad);
    DebugPuts(" lost=");
    DebugPutInt((int32_t) st.lost);
    DebugPuts(" ovf=");
    DebugPutInt((int32_t) st.overflow);
    DebugPuts(" lx=");
    DebugPutInt(in.lx);
    DebugPuts(" ly=");
    DebugPutInt(in.ly);
    DebugPuts(" gait=");
    DebugPuts(GaitStateName());
    DebugPuts(low_power ? " LOWPOWER" : "");
    DebugPuts(" coil=");
    DebugPuts(CoilStateName());
    DebugPuts(" bat=");
    DebugPutDeci(BatteryMillivolts() / 100);
    DebugPuts("V/");
    DebugPutInt(BatteryPercent());
    DebugPuts("%");
    DebugPuts(" t=");
    DebugPutInt((int32_t) now);
    DebugPuts(" us:");
    for (uint8_t i = 0; i < SERVO_LEG_COUNT; i++) {
        DebugPuts(" ");
        DebugPutInt(ServoGetPulse(i));
    }
    DebugPuts("\n");

    // 表情：屏幕状态、累计帧数、画一块屏和发一行的最长耗时（主循环被它卡住的最长时间）
    FaceStats fs;
    FaceAppTakeStats(&fs);
    DebugPuts("[face] lcd=");
    DebugPutInt(FaceAppDisplayStatus());
    DebugPuts(" pose=");
    DebugPuts(FacePoseName(FaceGetPose()));
    DebugPuts(" frames=");
    DebugPutInt((int32_t) fs.frames);
    DebugPuts(" render_max=");
    DebugPutInt((int32_t) fs.render_max_us);
    DebugPuts("us row_max=");
    DebugPutInt((int32_t) fs.row_max_us);
    DebugPuts("us\n");

    // IMU：加速度 mg（平放 az 约 1000），角速度 dps；touch = 开机以来摸了几次
    ImuData im;
    ImuGet(&im);
    DebugPuts("[imu] ok=");
    DebugPutInt(im.ok);
    DebugPuts(" a=");
    DebugPutInt(im.ax_mg);
    DebugPuts(",");
    DebugPutInt(im.ay_mg);
    DebugPuts(",");
    DebugPutInt(im.az_mg);
    DebugPuts("mg g=");
    DebugPutDeci(im.gx_dd);
    DebugPuts(",");
    DebugPutDeci(im.gy_dd);
    DebugPuts(",");
    DebugPutDeci(im.gz_dd);
    DebugPuts("dps touch=");
    DebugPutInt((int32_t) touch_count);
    DebugPuts("\n");

    // 超声：d = 距离（mm），timeout = 开机以来没回复的次数（一直涨说明没接好或跳线帽没插）
    DebugPuts("[sonar] ok=");
    DebugPutInt(Us100Ok());
    DebugPuts(" d=");
    DebugPutInt(Us100DistanceMm());
    DebugPuts("mm timeout=");
    DebugPutInt((int32_t) Us100Timeouts());
    DebugPuts(" tail=");
    DebugPutInt(RadioTailMm());   // 尾部 US-100 接在 ESP32 上，0 = 无效
    DebugPuts("mm\n");
}

int
main(void)
{
    CoilInit();   // 第一件事：电磁炮 PB4（FIRE）、PB5（充电）拉低，关掉 PB4 默认的上拉
    SysInit();
    DebugInit(115200);
    DebugPuts("\nDogX servo + gait + face test, NUCLEO-G474RE @ 170 MHz\n");
    PrintResetCause();

    ServoInit();
    ServoMovePose(pose_sit, 0);   // 舵机还没通电，直接把起始位置设成坐下
    GaitInit();
    ActionInit();
    ServoStartStaggered();
    if (SERVO_MID_TEST) {
        ServoHoldAll(1500);
        DebugPuts("[servo] MID TEST: all servos held at 1500 us, poses ignored, Y calibration still works\n");
    }
    RadioInit();
    SoundInit();
    SoundSetVolume(SOUND_VOLUME);
    BatteryInit();
    DebugPuts("[battery] ");
    DebugPutDeci(BatteryMillivolts() / 100);
    DebugPuts(" V at boot\n");
    if (FACE_PIN_TEST) {
        FacePinTest();
    }
    if (FACE_ENABLE) {
        FaceAppInit(SysMillis());   // 默认开心，和上电的坐下姿态一致
    }

    SdAudioInit();   // SD 卡在右眼的卡槽里，和屏幕共用 SPI2，所以放在屏幕初始化之后
    I2c1Init();
    I2cScan();
    voice_ok = Sen0539Init(VOICE_TRAIN_MODE ? VOICE_LEARN_VOLUME : VOICE_VOLUME, 0, 20);   // 开着播报，唤醒保持 20 s
    if (VOICE_TRAIN_MODE) {
        DebugPuts("[voice] TRAIN MODE: only printing CMDID, no actions\n");
    }
    DebugPuts(voice_ok ? "SEN0539 ready, say \"Hello Robot\"\n" : "SEN0539 not found at 0x64\n");
    if (voice_ok) {
        uint8_t wt = 0;
        uint8_t ok = Sen0539ReadWakeTime(&wt);
        DebugPuts("SEN0539 wake time read back: ");
        DebugPutInt(ok ? wt : -1);
        DebugPuts(" (should be 20)\n");
    }
    uint8_t imu = ImuInit();
    DebugPuts(imu ? "[imu] LSM6DSO found at 0x" : "[imu] LSM6DSO not found (0x6A / 0x6B)\n");
    if (imu) {
        DebugPuts(imu == 0x6A ? "6A\n" : "6B\n");
    }
    TouchInit();
    Us100Init();

    while (1) {
        RadioManager();
        SoundManager();
        AppManager();
        CoilUiManager();
        GaitManager();
        ActionManager();
        VoiceManager();
        HachimiManager();
        ImuManager();
        HeldManager();
        KaoManager();
        TouchManager();
        Us100Manager();
        BatteryManager();
        BatteryTrace();
        LowPowerManager();
        SnoreManager();
        IdleBarkManager();
        SoundManager();   // 一圈里补两次，表情绘图之前也补一次，留足余量
        ServoManager();
        FaceFollow();
        if (FACE_ENABLE) {
            FaceAppTask(SysMillis());
        }
        FaceTrace();
        GaitTrace();
        ReportManager();
        SerialKeyManager();
    }
}
