// ctrl_frame.h：ESP32 蓝牙桥发给 NUCLEO 的遥控数据帧格式
// 两块板子共用这一份定义，改格式时两边必须一起改。
//
// 一帧 23 字节，50 Hz（每 20 ms 一帧），115200 8N1，ESP32 GPIO17 (TX) -> NUCLEO PC5 (USART1_RX)
//
//  字节   内容
//  0..1   帧头 0xAA 0x55
//  2      序号 seq，每帧加 1，用来统计丢帧
//  3      状态 status，bit0 = 手柄已连接
//  4..5   buttons（小端），位定义见下面 CTRL_BTN_*
//  6      dpad，位定义见下面 CTRL_DPAD_*
//  7      misc 键（Xbox 键、View、Menu）
//  8..15  lx ly rx ry，int16 小端，范围约 -512..511，向上推时 y 为负
//  16..19 brake throttle，uint16 小端，扳机模拟量 0..1023
//  20..21 尾部 US-100 距离（mm），uint16 小端，0 = 无效（12-03 新加，US-100 接在 ESP32 上）
//  22     校验：第 2 到 21 字节逐个异或
//
// 手柄未连接时 ESP32 仍按 50 Hz 发帧，status bit0 = 0，手柄字段全为 0；尾部距离照常填。

#ifndef CTRL_FRAME_H
#define CTRL_FRAME_H

#include <stdint.h>

#define CTRL_FRAME_HEAD0      0xAA
#define CTRL_FRAME_HEAD1      0x55
#define CTRL_FRAME_LEN        23
#define CTRL_FRAME_PERIOD_MS  20
#define CTRL_FRAME_BAUD       115200

// 各字段在帧里的位置
#define CTRL_IDX_SEQ          2
#define CTRL_IDX_STATUS       3
#define CTRL_IDX_BUTTONS      4
#define CTRL_IDX_DPAD         6
#define CTRL_IDX_MISC         7
#define CTRL_IDX_LX           8
#define CTRL_IDX_LY           10
#define CTRL_IDX_RX           12
#define CTRL_IDX_RY           14
#define CTRL_IDX_BRAKE        16
#define CTRL_IDX_THROTTLE     18
#define CTRL_IDX_TAIL_MM      20
#define CTRL_IDX_XOR          22

#define CTRL_STATUS_CONNECTED 0x01
#define CTRL_STATUS_TAIL_OK   0x02   // 尾部 US-100 最近一次测距有效

// buttons：Bluepad32 按按键的位置编号，下面写的是 Xbox 手柄上的名字
#define CTRL_BTN_A            0x0001   // 下
#define CTRL_BTN_B            0x0002   // 右
#define CTRL_BTN_X            0x0004   // 左
#define CTRL_BTN_Y            0x0008   // 上
#define CTRL_BTN_LB           0x0010
#define CTRL_BTN_RB           0x0020
#define CTRL_BTN_LT           0x0040   // 扳机按到底时的数字量
#define CTRL_BTN_RT           0x0080
#define CTRL_BTN_LS           0x0100   // 按下左摇杆
#define CTRL_BTN_RS           0x0200   // 按下右摇杆

// dpad
#define CTRL_DPAD_UP          0x01
#define CTRL_DPAD_DOWN        0x02
#define CTRL_DPAD_RIGHT       0x04
#define CTRL_DPAD_LEFT        0x08

// 第 2 到 21 字节异或，结果应等于第 22 字节
static inline uint8_t
CtrlFrameXor(const uint8_t *f)
{
    uint8_t x = 0;
    for (int i = CTRL_IDX_SEQ; i < CTRL_IDX_XOR; i++) {
        x ^= f[i];
    }
    return x;
}

// 读小端 int16
static inline int16_t
CtrlGet16(const uint8_t *p)
{
    return (int16_t) ((uint16_t) p[0] | ((uint16_t) p[1] << 8));
}

#endif
