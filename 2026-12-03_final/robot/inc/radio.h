// radio.h：解析 ESP32 发来的手柄数据帧（格式见 common/inc/ctrl_frame.h）
//
// 输出给上层的摇杆值已经处理过：
//   - 手柄刚连上时取前 16 帧的平均值作为摇杆中点（开机时别碰摇杆）
//   - 死区 60，死区外重新拉伸到 -512..512
//   - y 轴翻转成“向上推为正”

#ifndef RADIO_H
#define RADIO_H

#include <stdint.h>
#include "ctrl_frame.h"

#define RADIO_TIMEOUT_MS   200   // 超过 200 ms 没收到有效帧就判定断线
#define RADIO_DEADZONE     60
#define RADIO_AXIS_MAX     512

typedef struct {
    uint16_t buttons;   // 当前按住的键，CTRL_BTN_*
    uint8_t dpad;       // CTRL_DPAD_*
    int16_t lx, ly;     // -512..512，右 / 上为正
    int16_t rx, ry;
    uint16_t brake;     // LT 模拟量 0..1023
    uint16_t throttle;  // RT 模拟量 0..1023
} RadioInput;

typedef struct {
    uint32_t ok;        // 校验通过的帧
    uint32_t bad;       // 校验错误
    uint32_t lost;      // 根据序号推算的丢帧
    uint32_t overflow;  // 串口溢出次数
} RadioStats;

void RadioInit(void);
void RadioManager(void);                  // 主循环里每圈调用：取字节、解析、判断超时

uint8_t RadioLinkOk(void);                // 1 = 200 ms 内收到过有效帧，且手柄处于连接状态
uint8_t RadioTakeLinkLost(void);          // 链路从正常变为断开的事件，读取后清除
void RadioGetInput(RadioInput *in);       // 断线时返回全 0
uint16_t RadioTakePressed(void);          // 上次读取以来新按下的键（上升沿），读取后清除
uint8_t RadioTakeDpadPressed(void);       // 同上，方向键
void RadioGetStats(RadioStats *st);
uint16_t RadioTailMm(void);               // 尾部 US-100 距离（mm，ESP32 测的），无效或 ESP32 断开时为 0

#endif
