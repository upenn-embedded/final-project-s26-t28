// imu.h：LSM6DSO 六轴 IMU（I2C1，地址 0x6A 或 0x6B，自动探测）
//
// 加速度 ±2 g、陀螺仪 ±250 dps，都是 104 Hz 输出。ImuManager() 每 50 ms 读一次，结果存起来，用 ImuGet() 取。
// INT1（PC1）暂时不用，靠轮询。

#ifndef IMU_H
#define IMU_H

#include <stdint.h>

typedef struct {
    int16_t ax_mg, ay_mg, az_mg;      // 加速度，单位 mg（平放时 az 约 1000）
    int16_t gx_dd, gy_dd, gz_dd;      // 角速度，单位 0.1 dps
    uint8_t ok;                       // 1 = 最近一次读取成功
} ImuData;

uint8_t ImuInit(void);                // 返回 I2C 地址（0x6A / 0x6B），找不到返回 0
void ImuManager(void);                // 主循环里每圈调用
void ImuGet(ImuData *d);

#endif
