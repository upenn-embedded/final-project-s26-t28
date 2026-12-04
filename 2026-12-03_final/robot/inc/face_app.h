// face_app.h：表情刷新调度
//
// 主循环每圈调用 FaceAppTask()，它每次只做一小块事情，避免长时间卡住主循环：
//   每 80 ms 一帧（约 12.5 帧/秒）：每圈画 16 行（两块屏共 20 块），画完后每圈发一行（左右交替）。
// 姿态被接受时调用 FaceAppSetPose()；被拒绝的姿态不要通知表情。
// 不读手柄、不清按键事件、不碰定时器和舵机。两块帧缓存共 80 KB RAM。

#ifndef FACE_APP_H
#define FACE_APP_H

#include "face.h"
#include <stdint.h>

typedef struct {
    uint32_t frames;          // 发完的帧数（开机累计）
    uint32_t render_max_us;   // 上次读取以来画一块（16 行）的最长耗时
    uint32_t row_max_us;      // 上次读取以来发一行的最长耗时
} FaceStats;

void FaceAppInit(uint32_t now);
void FaceAppSetPose(FacePose pose, uint32_t now);
void FaceAppTask(uint32_t now);
int FaceAppDisplayStatus(void);         // 0 = 屏幕初始化中，1 = 正常，-1 = SPI 出错（之后不再刷新）
void FaceAppTakeStats(FaceStats *st);   // 读出统计，并清零两个最大值

#endif
