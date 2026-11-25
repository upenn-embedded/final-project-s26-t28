// sen0539.h：DFRobot SEN0539 离线语音识别模块（DF2301Q），I2C 地址 0x64
//
// 模块侧面的拨码开关要拨到 I2C。
// 寄存器（来自 DFRobot_DF2301Q 库）：
//   0x02 读：最近一次识别到的命令编号 CMDID，0 = 没有新命令
//   0x03 写：按编号播放回复
//   0x04 写：1 = 静音（不播报），0 = 播报
//   0x05 写：音量 1..7
//   0x06 写：唤醒后保持的时间（秒）
// 唤醒词："Hello Robot" 的编号是 2（实测），自学习的唤醒词是 1；自学习的命令词从 5 开始。

#ifndef SEN0539_H
#define SEN0539_H

#include <stdint.h>

#define SEN0539_ADDR 0x64

uint8_t Sen0539Init(uint8_t volume, uint8_t mute, uint8_t wake_s);   // 1 = 找到模块
uint8_t Sen0539GetCmdId(void);                                       // 0 = 没有新命令（或读失败）
uint8_t Sen0539ReadCmdId(uint8_t *id);                               // 返回 1 = I2C 读成功，*id 是命令编号（0 = 没有新命令）
uint8_t Sen0539Play(uint8_t cmd_id);
uint8_t Sen0539ReadWakeTime(uint8_t *s);                             // 读回唤醒时间，用来确认读寄存器是否正常

#endif
