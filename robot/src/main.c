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
// 语音（先说唤醒词 "Hello Robot"）：stand up / sit down / lie down / goodbye = 站起 / 坐下 / 趴下 / 招手。
// 隐藏模式：说“哈基米南北绿豆”进入（再说一次退出，2 分钟没动静自动退出），模式里说“唱歌”播放音频，再说一次停止。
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
#include "launcher.h"
#include "gait.h"
#include "action.h"
#include "i2c1.h"
#include "sen0539.h"
#include "face_app.h"
#include "face_lcd.h"
#include "sound.h"
#include "battery.h"

#define APP_TICK_MS        20
#define POSE_MOVE_MS       700
#define CAL_JOG_DIV        64     // 摇杆值 / 64 = 每 20 ms 改变的微秒数
#define CAL_STEP_US        10
#define CAL_REPORT_MS      500
#define STATUS_REPORT_MS   1000
#define FACE_ENABLE        1      // 0 = 不初始化屏幕、不刷新表情（排查问题时用）
#define FACE_PIN_TEST      0      // 1 = 屏幕接线测试：6 根信号线轮流拉高 3 秒，用万用表在屏幕排针上量

// 姿态：8 个腿部关节的角度（0.1°），顺序同 servo.h。左右两侧已经用 dir 统一方向，所以数值左右相同。
// 蜘蛛式腿：髋舵机竖装，大腿在水平面里摆，正 = 脚往前；膝舵机在大腿外端，正 = 小腿往外上方收（抬脚）。
// 站立 = 大腿斜 45° 伸出、小腿竖直（标定见 servo.c）。脚着地时膝往正方向转，这个角的机身就下沉。
static const int16_t pose_stand[SERVO_LEG_COUNT] = {0, 0, 0, 0, 0, 0, 0, 0};
static const int16_t pose_sit[SERVO_LEG_COUNT] = {0, 0, 0, 0, 0, 450, 0, 450};      // 后膝收起，屁股下沉
static const int16_t pose_lie[SERVO_LEG_COUNT] = {0, 600, 0, 600, 0, 600, 0, 600};  // 四个膝都收起，肚子贴地

static uint8_t cal_mode = 0;
static uint8_t low_power = 0;   // 电池 CRITICAL：趴下休息，不接受动作命令，充上电（回到 ok）才恢复
static uint8_t cal_sel = 0;
static int32_t cal_us = 1500;
static int32_t cal_acc = 0;

static uint32_t app_t = 0;
static uint32_t report_t = 0;

// 姿态被接受时换表情（同一个表情重复设置不会重新过渡）
static void
SetFace(FacePose f)
{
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
    LauncherSetArmed(0);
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
    LauncherInit();   // 发射器两个舵机回到待机角度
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

    // RB：按住 LB 时是发射（在下面处理），没按 LB 时是招手
    if ((pressed & CTRL_BTN_RB) && !(in->buttons & CTRL_BTN_LB)) {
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
        DebugPuts("stand\n");
        ServoMovePose(pose_stand, POSE_MOVE_MS);
        SetFace(FACE_PLAYFUL_STAND);
    }
    if (pressed & CTRL_BTN_B) {
        DebugPuts("sit\n");
        ServoMovePose(pose_sit, POSE_MOVE_MS);
        SetFace(FACE_HAPPY_SIT);
    }
    if (pressed & CTRL_BTN_X) {
        DebugPuts("lie down\n");
        ServoMovePose(pose_lie, POSE_MOVE_MS);
        SetFace(FACE_SLEEPY_LIE);
    }
    if (pressed & CTRL_BTN_RB) {
        if (LauncherFire()) {
            DebugPuts("FIRE\n");
        } else if (!LauncherIsArmed()) {
            DebugPuts("RB ignored: hold LB to arm\n");
        } else {
            DebugPuts("RB ignored: launcher busy\n");
        }
    }
}

static void
AppManager(void)
{
    if (RadioTakeLinkLost()) {
        DebugPuts("link lost: hold position, launcher disarmed\n");
        ActionStop();
        GaitHalt();
        LauncherSetArmed(0);
    }

    uint32_t now = SysMillis();
    if (now - app_t < APP_TICK_MS) {
        return;
    }
    app_t = now;

    if (!RadioLinkOk()) {
        GaitSetCommand(0, 0);
        LauncherSetArmed(0);
        return;
    }

    if (low_power) {
        // 电量太低：手柄只读不执行（把按键事件取走，免得恢复后一下子补执行）
        static uint32_t note_t = 0;
        uint16_t p = RadioTakePressed();
        (void) RadioTakeDpadPressed();
        GaitSetCommand(0, 0);
        LauncherSetArmed(0);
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
        LauncherSetArmed((in.buttons & CTRL_BTN_LB) ? 1 : 0);   // 只有按住 LB 才算解锁
        NormalManager(&in, pressed);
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
#define VOICE_STAND   0   // "stand up"      站起来
#define VOICE_SIT     5   // "sit down"      坐下
#define VOICE_LIE     0   // "lie down"      趴下
#define VOICE_GOODBYE 0   // "goodbye"       招手
#define VOICE_HACHIMI 0   // "哈基米南北绿豆"  进入 / 退出哈基米模式（隐藏模式）
#define VOICE_SING    0   // "唱歌"           哈基米模式里：开始 / 停止播放音频

#define HACHIMI_TIMEOUT_MS 120000   // 哈基米模式里 2 分钟没有新命令、也没在放歌，自动退出
#define SOUND_VOLUME       128      // 0..256。PAM8302 增益很大，太响或破音就调小（板上的电位器也能调）

static uint8_t hachimi = 0;
static uint32_t hachimi_t = 0;

static void
HachimiExit(const char *why)
{
    hachimi = 0;
    if (SoundIsPlaying()) {
        SoundStop();
    }
    DebugPuts("[voice] hachimi mode OFF (");
    DebugPuts(why);
    DebugPuts(")\n");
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
            DebugPuts("[voice] hachimi mode ON, say the sing command\n");
            SetFace(FACE_HAPPY_SIT);
        }
        return 1;
    }
    if (VOICE_SING != 0 && id == VOICE_SING) {
        if (!hachimi) {
            DebugPuts("[voice] sing ignored: not in hachimi mode\n");
        } else if (SoundIsPlaying()) {
            hachimi_t = SysMillis();
            SoundStop();
            DebugPuts("[sound] stopped\n");
        } else {
            hachimi_t = SysMillis();
            if (SoundPlay(audio_song, audio_song_len)) {
                DebugPuts("[sound] playing song, ");
                DebugPutInt((int32_t) (audio_song_len / SOUND_RATE_HZ));
                DebugPuts(" s\n");
                SetFace(FACE_HAPPY_SIT);
            } else {
                DebugPuts("[sound] no audio data (src/audio_song_data.c missing)\n");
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
    if (VOICE_STAND != 0 && id == VOICE_STAND) {
        DebugPuts("voice: stand\n");
        ServoMovePose(pose_stand, POSE_MOVE_MS);
        SetFace(FACE_PLAYFUL_STAND);
    } else if (VOICE_SIT != 0 && id == VOICE_SIT) {
        DebugPuts("voice: sit\n");
        ServoMovePose(pose_sit, POSE_MOVE_MS);
        SetFace(FACE_HAPPY_SIT);
    } else if (VOICE_LIE != 0 && id == VOICE_LIE) {
        DebugPuts("voice: lie down\n");
        ServoMovePose(pose_lie, POSE_MOVE_MS);
        SetFace(FACE_SLEEPY_LIE);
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
    }
    was_playing = now_playing;
    if (hachimi && !now_playing && SysMillis() - hachimi_t >= HACHIMI_TIMEOUT_MS) {
        HachimiExit("timeout");
    }
}

// 每 300 ms 读一次命令编号（和 DFRobot 例程一样，读得太快会干扰模块的其他功能）。
// 只在编号“新出现”时算一次命令：上次读到 0 或别的编号，这次读到非 0。
// 这样即使模块的编号寄存器读完不清零，同一句话也只触发一次。
#define VOICE_POLL_MS 300

static void
VoiceManager(void)
{
    static uint8_t last_id = 0;

    if (!voice_ok || SysMillis() - voice_t < VOICE_POLL_MS) {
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
        VoiceCommand(id);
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
// 开始走 = 吐舌头；开始招手 = 开心；招手做完回到站立 = 吐舌头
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
        SetFace(FACE_HAPPY_SIT);
    }
    if (!action && was_action) {
        SetFace(FACE_PLAYFUL_STAND);
    }
    was_walk = walk;
    was_action = action;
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
        LauncherSetArmed(0);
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
    DebugPuts(" armed=");
    DebugPutInt(LauncherIsArmed());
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
}

int
main(void)
{
    SysInit();
    DebugInit(115200);
    DebugPuts("\nDogX servo + gait + face test, NUCLEO-G474RE @ 170 MHz\n");
    PrintResetCause();

    ServoInit();
    LauncherInit();
    ServoMovePose(pose_sit, 0);   // 舵机还没通电，直接把起始位置设成坐下
    GaitInit();
    ActionInit();
    ServoStartStaggered();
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

    I2c1Init();
    I2cScan();
    voice_ok = Sen0539Init(3, 0, 20);   // 测试：音量 3，开着播报，唤醒保持 20 s
    DebugPuts(voice_ok ? "SEN0539 ready, say \"Hello Robot\"\n" : "SEN0539 not found at 0x64\n");
    if (voice_ok) {
        uint8_t wt = 0;
        uint8_t ok = Sen0539ReadWakeTime(&wt);
        DebugPuts("SEN0539 wake time read back: ");
        DebugPutInt(ok ? wt : -1);
        DebugPuts(" (should be 20)\n");
    }

    while (1) {
        RadioManager();
        SoundManager();
        AppManager();
        LauncherManager();
        GaitManager();
        ActionManager();
        VoiceManager();
        HachimiManager();
        BatteryManager();
        BatteryTrace();
        LowPowerManager();
        SoundManager();   // 一圈里补两次，表情绘图之前也补一次，留足余量
        ServoManager();
        FaceFollow();
        if (FACE_ENABLE) {
            FaceAppTask(SysMillis());
        }
        FaceTrace();
        GaitTrace();
        ReportManager();
    }
}
