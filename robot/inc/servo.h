// servo.h：舵机角度控制（标定、限位、平滑运动、逐个上电）
//
// 角度单位是 0.1°（deci-degree），以“站立姿态”为 0：
//   标定时把每个关节摆到站立位置，记下这时的脉宽写进 servo.c 的 center_us，
//   所以 ServoMovePose(全 0) 就是站立。
// 正方向：dir = +1 时角度增大脉宽增大。左右两侧舵机安装方向相反，用 dir 统一成同一个物理方向。

#ifndef SERVO_H
#define SERVO_H

#include <stdint.h>

enum {
    SERVO_FL_HIP = 0,   // 左前 髋
    SERVO_FL_KNEE,      // 左前 膝
    SERVO_FR_HIP,       // 右前 髋
    SERVO_FR_KNEE,      // 右前 膝
    SERVO_RL_HIP,       // 左后 髋
    SERVO_RL_KNEE,      // 左后 膝
    SERVO_RR_HIP,       // 右后 髋
    SERVO_RR_KNEE,      // 右后 膝
    SERVO_FEED,         // 发射器 推送
    SERVO_RELEASE,      // 发射器 释放
    SERVO_COUNT
};

#define SERVO_LEG_COUNT   8
#define SERVO_UPDATE_MS   20   // 每 20 ms 更新一次，和 PWM 周期一致

void ServoInit(void);                                        // 初始化 PWM，所有舵机先不输出
void ServoManager(void);                                     // 主循环里每圈调用

void ServoStartStaggered(void);                              // 每 150 ms 打开一路输出，避免 10 个舵机同时启动的电流冲击
uint8_t ServoAllStarted(void);

void ServoMoveTo(uint8_t id, int16_t angle_d, uint16_t dur_ms);         // 在 dur_ms 内平滑转到 angle_d（0.1°），dur_ms = 0 直接跳过去
void ServoMovePose(const int16_t pose[SERVO_LEG_COUNT], uint16_t dur_ms); // 8 个腿部关节一起动
void ServoStopAll(void);                                     // 所有舵机停在当前位置
uint8_t ServoIsBusy(uint8_t id);
uint8_t ServoAnyLegBusy(void);

void ServoHoldAll(uint16_t pulse_us);                       // 所有舵机固定在这个脉宽，之后的角度命令（站坐趴、走路、招手）都不执行，标定模式仍能调（装舵盘、重新标定用）
void ServoSetRawUs(uint8_t id, uint16_t pulse_us);           // 标定用：直接给脉宽，不经过角度换算
int16_t ServoGetAngle(uint8_t id);                           // 当前角度（0.1°）
uint16_t ServoGetPulse(uint8_t id);                          // 当前脉宽（µs）
const char *ServoName(uint8_t id);

#endif
