// battery.h：2S 锂电池电压检测（PA0，100 kΩ / 47 kΩ 分压）
//
// 电池 + （开关之后）─ 100 kΩ ─┬─ 47 kΩ ─ GND
//                              └─ PA0（再并一个 100 nF 到 GND 更稳）
// 8.4 V 时 PA0 约 2.69 V。每 200 ms 采 8 次取平均，再做慢速滤波（舵机动作时电压会瞬间下跌）。

#ifndef BATTERY_H
#define BATTERY_H

#include <stdint.h>

typedef enum {
    BATT_NONE = 0,   // 读数低于 3 V：没接电池（只插了 USB）或分压没接
    BATT_OK,
    BATT_LOW,        // 每节低于约 3.45 V：该充电了
    BATT_CRITICAL,   // 每节低于约 3.25 V：马上停机充电，再用电池保护板会断电
} BattState;

void BatteryInit(void);
void BatteryManager(void);
uint16_t BatteryMillivolts(void);   // 滤波后的电池电压（mV）
uint8_t BatteryPercent(void);       // 0..100，按静置电压估算，带载时偏低
BattState BatteryState(void);
const char *BatteryStateName(void);

#endif
