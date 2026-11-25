// action.h：固定动作（关键帧序列）
//
// 每个动作是一串 8 个腿部关节的姿态（0.1°，以站立为 0），相邻两帧之间用 servo 模块的 S 形插值平滑过渡。
// 上一帧转完（所有腿部舵机都不忙）才开始下一帧。动作做完回到站立。

#ifndef ACTION_H
#define ACTION_H

#include <stdint.h>

typedef enum {
    ACTION_WAVE = 0,   // 招手：身体后坐，左前腿抬起左右挥三下，再放下
    ACTION_COUNT
} ActionId;

void ActionInit(void);
void ActionManager(void);          // 主循环里每圈调用
uint8_t ActionStart(ActionId id);  // 返回 1 = 已开始；0 = 正在做别的动作
void ActionStop(void);             // 立刻停在当前位置（断线、进入标定模式时用）
uint8_t ActionIsActive(void);

#endif
