// joystick_servo_demo.c：手柄摇杆控制一个舵机的演示程序
//
// 用法：工程里用这个文件代替 src/main.c（两个文件都有 main()，只能留一个），
//       其他 src/ 下的文件（sys、pwm、servo、usart1、radio、debug）照常加入。
//       launcher.c 不需要。
//
// 效果：
//   左摇杆往前推  -> 舵机朝一个方向连续转，推得越多转得越快
//   左摇杆往后推  -> 反方向转
//   松手          -> 停在当前角度
//   按 A          -> 回到中间位置
//   断线          -> 停在当前角度，不再动
// SG92R 总行程约 180°，程序限制在中位左右各 80°，转到头会停住。
// 如果方向和想要的相反，把 DEMO_DIR 改成 -1。
//
// 接线：
//   舵机 橙（信号）-> PA8（Arduino D7），红 -> 5V，棕 -> GND
//   ESP32 GPIO17 -> PC5（Arduino D0），ESP32 GND -> GND
//   只接一个空载舵机时可以从 NUCLEO 的 5V 取电，舵机电源上并一个 1000 µF 电容。
// 调试信息：ST-LINK 虚拟串口，115200 8N1。

#include "sys.h"
#include "debug.h"
#include "servo.h"
#include "radio.h"

#define DEMO_SERVO        SERVO_FL_HIP   // 0 号舵机，PA8
#define DEMO_DIR          (+1)           // 方向反了改成 -1
#define DEMO_LIMIT_D      800            // 最大角度 ±80.0°（单位 0.1°）
#define DEMO_MAX_SPEED_D  1200           // 摇杆推到底时的速度：120.0°/s
#define DEMO_TICK_MS      20
#define DEMO_REPORT_MS    200

static int32_t angle_d = 0;              // 当前角度，单位 0.1°，0 = 中位

int
main(void)
{
    SysInit();
    DebugInit(115200);
    DebugPuts("\nDogX joystick servo demo\n");

    ServoInit();
    ServoMoveTo(DEMO_SERVO, 0, 0);       // 上电先停在中位
    ServoStartStaggered();
    RadioInit();

    uint32_t tick_t = 0;
    uint32_t report_t = 0;

    while (1) {
        RadioManager();
        ServoManager();

        if (RadioTakeLinkLost()) {
            DebugPuts("link lost: hold position\n");
        }

        uint32_t now = SysMillis();
        if (now - tick_t >= DEMO_TICK_MS) {
            tick_t = now;
            if (RadioLinkOk()) {
                RadioInput in;
                RadioGetInput(&in);   // ly 已经去过中点、加过死区，向上推为正，范围 -512..512

                if (RadioTakePressed() & CTRL_BTN_A) {
                    angle_d = 0;
                    DebugPuts("center\n");
                }

                // 摇杆量换算成每 20 ms 的角度增量：推到底时 120°/s × 0.02 s = 2.4° = 24（0.1°）
                int32_t step = (int32_t) in.ly * (DEMO_MAX_SPEED_D * DEMO_TICK_MS / 1000) / 512;
                angle_d += DEMO_DIR * step;
                if (angle_d > DEMO_LIMIT_D) {
                    angle_d = DEMO_LIMIT_D;
                }
                if (angle_d < -DEMO_LIMIT_D) {
                    angle_d = -DEMO_LIMIT_D;
                }
                ServoMoveTo(DEMO_SERVO, (int16_t) angle_d, 0);
            }
        }

        if (now - report_t >= DEMO_REPORT_MS) {
            report_t = now;
            DebugPuts("link=");
            DebugPutInt(RadioLinkOk());
            DebugPuts(" angle=");
            DebugPutDeci(angle_d);
            DebugPuts(" deg pulse=");
            DebugPutInt(ServoGetPulse(DEMO_SERVO));
            DebugPuts(" us\n");
        }
    }
}
