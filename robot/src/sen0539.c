// sen0539.c：语音识别模块驱动

#include "i2c1.h"
#include "sen0539.h"

#define REG_CMDID       0x02
#define REG_PLAY_CMDID  0x03
#define REG_SET_MUTE    0x04
#define REG_SET_VOLUME  0x05
#define REG_WAKE_TIME   0x06

uint8_t
Sen0539Init(uint8_t volume, uint8_t mute, uint8_t wake_s)
{
    if (!I2c1Probe(SEN0539_ADDR)) {
        return 0;
    }
    I2c1WriteReg(SEN0539_ADDR, REG_SET_VOLUME, volume);
    I2c1WriteReg(SEN0539_ADDR, REG_SET_MUTE, mute);
    I2c1WriteReg(SEN0539_ADDR, REG_WAKE_TIME, wake_s);
    return 1;
}

// 读一个寄存器：写寄存器号后重复起始再读（见 i2c1.c 的 I2c1ReadReg）
static uint8_t
ReadReg(uint8_t reg, uint8_t *v)
{
    *v = 0;
    return I2c1ReadReg(SEN0539_ADDR, reg, v);
}

uint8_t
Sen0539ReadCmdId(uint8_t *id)
{
    return ReadReg(REG_CMDID, id);
}

uint8_t
Sen0539ReadWakeTime(uint8_t *s)
{
    return ReadReg(REG_WAKE_TIME, s);
}

uint8_t
Sen0539GetCmdId(void)
{
    uint8_t id = 0;
    (void) Sen0539ReadCmdId(&id);
    return id;
}

uint8_t
Sen0539Play(uint8_t cmd_id)
{
    return I2c1WriteReg(SEN0539_ADDR, REG_PLAY_CMDID, cmd_id);
}
