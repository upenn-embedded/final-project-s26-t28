// action.h：固定动作（关键帧序列）
//
// 每个动作是一串 8 个腿部关节的姿态（0.1°，以站立为 0），相邻两帧之间用 servo 模块的 S 形插值平滑过渡。
// 上一帧转完（所有腿部舵机都不忙）才开始下一帧。动作做完回到站立。

#ifndef ACTION_H
#define ACTION_H

#include <stdint.h>

typedef enum {
    ACTION_WAVE = 0,   // 招手：身体后坐，左前腿抬起左右挥三下，再放下
    ACTION_WAG,        // 摇尾巴（被摸下巴）：前身压低“伸懒腰”，屁股左右扭四下，再站直
    ACTION_WAND,       // 挥魔杖（曼波，expelliarmus）：身体往左后撑稳，右前腿抬起，爪尖小范围画三圈，再往前一点“施咒”，放下
    ACTION_DANCE,      // 跳舞（曼波，来跳支舞）：跟着 130 BPM 的节拍左右晃、扭腰、上下颠、扭屁股，一遍约 7.4 s；音乐没放完就接着再跳一遍
    ACTION_COUNT
} ActionId;

void ActionInit(void);
void ActionManager(void);          // 主循环里每圈调用
uint8_t ActionStart(ActionId id);  // 返回 1 = 已开始；0 = 正在做别的动作
void ActionStop(void);             // 立刻停在当前位置（断线、进入标定模式时用）
uint8_t ActionIsActive(void);
int8_t ActionCurrent(void);       // 正在做的动作编号，没在做返回 -1

#endif
