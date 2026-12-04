// imu.c：LSM6DSO 驱动（轮询）

#include "sys.h"
#include "i2c1.h"
#include "imu.h"

#define REG_WHO_AM_I  0x0F   // 应读到 0x6C
#define REG_CTRL1_XL  0x10
#define REG_CTRL2_G   0x11
#define REG_CTRL3_C   0x12
#define REG_OUTX_L_G  0x22   // 从这里连续 12 字节：陀螺 X Y Z，加速度 X Y Z（低字节在前）
#define WHO_AM_I_VAL  0x6C
#define IMU_READ_MS   50

static uint8_t imu_addr = 0;
static uint32_t read_t = 0;
static ImuData last;

uint8_t
ImuInit(void)
{
    static const uint8_t cand[2] = {0x6A, 0x6B};
    imu_addr = 0;
    for (uint8_t i = 0; i < 2; i++) {
        uint8_t who = 0;
        if (I2c1ReadReg(cand[i], REG_WHO_AM_I, &who) && who == WHO_AM_I_VAL) {
            imu_addr = cand[i];
            break;
        }
    }
    if (!imu_addr) {
        return 0;
    }
    I2c1WriteReg(imu_addr, REG_CTRL3_C, 0x44);    // BDU = 1（高低字节同一次采样），IF_INC = 1（连续读地址自动加）
    I2c1WriteReg(imu_addr, REG_CTRL1_XL, 0x40);   // 加速度 104 Hz，±2 g
    I2c1WriteReg(imu_addr, REG_CTRL2_G, 0x40);    // 陀螺仪 104 Hz，±250 dps
    return imu_addr;
}

void
ImuManager(void)
{
    if (!imu_addr) {
        return;
    }
    uint32_t now = SysMillis();
    if (now - read_t < IMU_READ_MS) {
        return;
    }
    read_t = now;

    uint8_t reg = REG_OUTX_L_G;
    uint8_t b[12];
    if (!I2c1Write(imu_addr, &reg, 1) || !I2c1Read(imu_addr, b, 12)) {
        last.ok = 0;
        return;
    }
    int16_t r[6];
    for (uint8_t i = 0; i < 6; i++) {
        r[i] = (int16_t) ((uint16_t) b[2 * i] | ((uint16_t) b[2 * i + 1] << 8));
    }
    // 陀螺 8.75 mdps/LSB -> 0.1 dps = raw * 35 / 400；加速度 0.061 mg/LSB -> mg = raw * 61 / 1000
    last.gx_dd = (int16_t) ((int32_t) r[0] * 35 / 400);
    last.gy_dd = (int16_t) ((int32_t) r[1] * 35 / 400);
    last.gz_dd = (int16_t) ((int32_t) r[2] * 35 / 400);
    last.ax_mg = (int16_t) ((int32_t) r[3] * 61 / 1000);
    last.ay_mg = (int16_t) ((int32_t) r[4] * 61 / 1000);
    last.az_mg = (int16_t) ((int32_t) r[5] * 61 / 1000);
    last.ok = 1;
}

void
ImuGet(ImuData *d)
{
    *d = last;
}
