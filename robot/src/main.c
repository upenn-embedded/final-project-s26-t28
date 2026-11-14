// main.c：舵机控制测试程序（NUCLEO-G474RE + ESP32 蓝牙桥 + Xbox 手柄）
//
// 上电：10 个舵机每隔 80 ms 依次通电，摆到“坐下”姿态。
//
// 手柄操作：
//   A          站立（所有腿部关节回到标定的 0°）
//   B          坐下
//   X          趴下
//   Y          进入 / 退出标定模式
//   按住 LB    发射器解锁；解锁状态下新按下 RB 发射一次
//
// 标定模式（Y 进入）：
//   方向键 上 / 下   选择舵机 0..9（串口会打印名字）
//   左摇杆 左右      连续调节当前舵机的脉宽，推到底约 400 µs/s
//   方向键 左 / 右   脉宽 -10 / +10 µs 微调
//   X                打印当前舵机的脉宽
//   把每个关节调到站立位置，记下脉宽，填进 servo.c 的 center_us。
//
// 断线（200 ms 收不到有效帧，或手柄断开）：腿停在当前位置，发射器失去解锁。
// 调试信息：ST-LINK 虚拟串口，115200 8N1。

#include "sys.h"
#include "debug.h"
#include "servo.h"
#include "radio.h"
#include "launcher.h"

#define APP_TICK_MS        20
#define POSE_MOVE_MS       700
#define CAL_JOG_DIV        64     // 摇杆值 / 64 = 每 20 ms 改变的微秒数
#define CAL_STEP_US        10
#define CAL_REPORT_MS      500
#define STATUS_REPORT_MS   2000

// 姿态：8 个腿部关节的角度（0.1°），顺序同 servo.h。左右两侧已经用 dir 统一方向，所以数值左右相同。
// 髋：正 = 腿往前摆；膝：正 = 小腿往回收。下面是占位值，组装后按实物调整。
static const int16_t pose_stand[SERVO_LEG_COUNT] = {0, 0, 0, 0, 0, 0, 0, 0};
static const int16_t pose_sit[SERVO_LEG_COUNT] = {0, 0, 0, 0, -200, 450, -200, 450};
static const int16_t pose_lie[SERVO_LEG_COUNT] = {300, 600, 300, 600, -300, 600, -300, 600};

static uint8_t cal_mode = 0;
static uint8_t cal_sel = 0;
static int32_t cal_us = 1500;
static int32_t cal_acc = 0;

static uint32_t app_t = 0;
static uint32_t report_t = 0;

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
    ServoStopAll();
    LauncherSetArmed(0);
    cal_us = ServoGetPulse(cal_sel);
    DebugPuts("== calibration mode: dpad up/down select, left stick X jog, dpad left/right +-10us, X print, Y exit ==\n");
    PrintCalLine();
}

static void
ExitCal(void)
{
    cal_mode = 0;
    DebugPuts("== calibration mode off ==\n");
    ServoMovePose(pose_sit, POSE_MOVE_MS);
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
NormalManager(uint16_t pressed)
{
    if (pressed & CTRL_BTN_A) {
        DebugPuts("stand\n");
        ServoMovePose(pose_stand, POSE_MOVE_MS);
    }
    if (pressed & CTRL_BTN_B) {
        DebugPuts("sit\n");
        ServoMovePose(pose_sit, POSE_MOVE_MS);
    }
    if (pressed & CTRL_BTN_X) {
        DebugPuts("lie down\n");
        ServoMovePose(pose_lie, POSE_MOVE_MS);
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
        ServoStopAll();
        LauncherSetArmed(0);
    }

    uint32_t now = SysMillis();
    if (now - app_t < APP_TICK_MS) {
        return;
    }
    app_t = now;

    if (!RadioLinkOk()) {
        LauncherSetArmed(0);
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
        NormalManager(pressed);
    }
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
    if (now - report_t < STATUS_REPORT_MS) {
        return;
    }
    report_t = now;

    RadioStats st;
    RadioInput in;
    RadioGetStats(&st);
    RadioGetInput(&in);
    DebugPuts("link=");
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
    DebugPuts(" armed=");
    DebugPutInt(LauncherIsArmed());
    DebugPuts(" FL_HIP=");
    DebugPutDeci(ServoGetAngle(SERVO_FL_HIP));
    DebugPuts("deg\n");
}

int
main(void)
{
    SysInit();
    DebugInit(115200);
    DebugPuts("\nDogX servo test, NUCLEO-G474RE @ 170 MHz\n");

    ServoInit();
    LauncherInit();
    ServoMovePose(pose_sit, 0);   // 舵机还没通电，直接把起始位置设成坐下
    ServoStartStaggered();
    RadioInit();

    while (1) {
        RadioManager();
        AppManager();
        LauncherManager();
        ServoManager();
        ReportManager();
    }
}
