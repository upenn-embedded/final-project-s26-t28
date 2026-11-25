// face.h：双屏像素眼睛的动画和绘图（纯软件，不碰任何硬件）
//
// 两块 128×160 竖屏，RGB565。三个表情对应三个姿态：
//   FACE_HAPPY_SIT       坐下：^ ^ 弯眼 + 腮红，隔一会儿蹦一下
//   FACE_PLAYFUL_STAND   站立 / 行走：大圆眼 + 瞳孔 + 高光，眨眼，四处看
//   FACE_SLEEPY_LIE      趴下：闭眼随呼吸明暗，右眼上方飘 z
// 换表情时 650 ms 交叉淡化；过渡中途再换目标，从当前混合状态接着走，不会跳。
// 两块屏各是一只眼睛（没有鼻子和嘴），16×20 的 LED 点阵风格。

#ifndef FACE_H
#define FACE_H

#include <stdint.h>

#define FACE_W     128
#define FACE_H_PIX 160

typedef enum {
    FACE_HAPPY_SIT = 0,
    FACE_PLAYFUL_STAND,
    FACE_SLEEPY_LIE,
} FacePose;

void FaceInit(uint32_t now);                     // 初始表情：开心（和上电的坐下姿态一致）
void FaceSetPose(FacePose pose, uint32_t now);   // 和当前目标相同时什么都不做
FacePose FaceGetPose(void);
const char *FacePoseName(FacePose pose);

// 画一块屏（side 0 = 左屏，1 = 右屏）的第 y0..y1-1 行，写进调用者给的 FACE_W*FACE_H_PIX 缓冲区。
// 一次只画几行，一帧的计算就能分散到很多圈主循环里。同一帧的各块要用同一个 now。
void FaceRenderRows(uint32_t now, uint8_t side, uint16_t *buf, uint16_t y0, uint16_t y1);

#endif
