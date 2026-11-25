// gait.h：小跑（trot）步态
//
// 对角两条腿一组同时动：左前 + 右后 一组，右前 + 左后 一组，两组相差半个周期。
// 腿是蜘蛛式：髋在水平面里前后摆，膝负责抬脚。每条腿一个周期分两半：
//   摆动相（前半）：膝关节收起抬脚，髋关节带着脚从后往前摆（S 形曲线）
//   支撑相（后半）：膝关节回到站立角度，脚着地，髋关节从前往后匀速推，身体向前走
//
// 角度都以站立姿态为 0（见 servo.h），所以步态的输出就是在站立姿态上加的偏移。
// 速度由步幅决定，步频固定；左右两侧步幅不同就能转弯。

#ifndef GAIT_H
#define GAIT_H

#include <stdint.h>

void GaitInit(void);
void GaitManager(void);                          // 主循环里每圈调用，内部每 20 ms 更新一次

void GaitSetCommand(int16_t speed, int16_t turn); // -512..512：speed 正 = 前进，turn 正 = 右转；都为 0 时停下
void GaitHalt(void);                             // 立刻停在当前位置（断线、进入标定模式时用）
uint8_t GaitIsActive(void);                      // 1 = 正在起步、行走或收步
const char *GaitStateName(void);

#endif
