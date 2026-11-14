// launcher.h：飞盘发射器（两个舵机：释放 + 推送）
// 安全规则：只有“已解锁”（按住 LB）时，RB 新按下才会发射；断线立即解锁失效。

#ifndef LAUNCHER_H
#define LAUNCHER_H

#include <stdint.h>

void LauncherInit(void);
void LauncherManager(void);
void LauncherSetArmed(uint8_t armed);
uint8_t LauncherFire(void);      // 已解锁且空闲时开始一次发射，返回 1；否则返回 0
uint8_t LauncherIsBusy(void);
uint8_t LauncherIsArmed(void);

#endif
