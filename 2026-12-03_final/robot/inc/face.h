// face.h：双屏像素眼睛的动画和绘图（纯软件，不碰任何硬件）
//
// 两块 128×160 竖屏，RGB565。前三个表情对应三个姿态，第四个是被摸时的，第五个是被抱起来时的，第六个是哈基米模式的：
//   FACE_HAPPY_SIT       坐下：^ ^ 弯眼 + 腮红，隔一会儿蹦一下
//   FACE_PLAYFUL_STAND   站立 / 行走：大圆眼 + 瞳孔 + 高光，眨眼，四处看
//   FACE_SLEEPY_LIE      趴下：闭眼随呼吸明暗，右眼上方飘 z
//   FACE_LOVE            被摸下巴：粉色爱心眼随心跳一大一小，旁边闪小星星
//   FACE_NERVOUS         被抱起来：瞪大的眼睛、缩小的瞳孔乱抖，额头一滴汗往下滑
//   哈基米模式一套颜文字脸（淡青色线条，外侧都有三根会抖的胡须）：
//   FACE_HACHIMI         > <  挤眼（进入哈基米模式、被摸下巴）
//   FACE_K_SMILE         ^ ^  笑眯眯（曼波坐下）
//   FACE_K_SLEEP         - -  闭眼，内侧飘 z（曼波趴下）
//   FACE_K_ROUND         ◕ ◕  圆眼睛、瞳孔偏下（曼波起立）
//   FACE_K_MEH           = =  无语的半眯眼（回答“曼波在吗”：叫你爹干嘛）
//   FACE_K_HEART         ♡ ♡  粉色空心爱心，随心跳一大一小（曼波，I love you）
//   FACE_K_MUSIC         ^ ^  + 外侧往上飘的音符（来首歌，曼波）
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
    FACE_LOVE,
    FACE_NERVOUS,
    FACE_HACHIMI,
    FACE_K_SMILE,
    FACE_K_SLEEP,
    FACE_K_ROUND,
    FACE_K_MEH,
    FACE_K_HEART,
    FACE_K_MUSIC,
    FACE_BATTERY,      // 电量：左眼电池图标（按电量填充、变色），右眼百分比数字
    FACE_ZAP,          // 电磁炮充电中：黄色三角警告牌 + 闪电，一闪一闪
    FACE_ALERT,        // 红色警告：红圈 + 感叹号，闪烁（充电超时没发射）
    FACE_COUNT
} FacePose;

void FaceInit(uint32_t now);                     // 初始表情：开心（和上电的坐下姿态一致）
void FaceSetPose(FacePose pose, uint32_t now);   // 和当前目标相同时什么都不做
FacePose FaceGetPose(void);
const char *FacePoseName(FacePose pose);
void FaceSetBattery(int pct);                    // 电量表情显示的百分比，-1 = 读不到电量（显示 --）

// 画一块屏（side 0 = 左屏，1 = 右屏）的第 y0..y1-1 行，写进调用者给的 FACE_W*FACE_H_PIX 缓冲区。
// 一次只画几行，一帧的计算就能分散到很多圈主循环里。同一帧的各块要用同一个 now。
void FaceRenderRows(uint32_t now, uint8_t side, uint16_t *buf, uint16_t y0, uint16_t y1);

#endif
