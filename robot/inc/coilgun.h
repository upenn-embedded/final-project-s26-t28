// coilgun.h：电磁炮（线圈炮）的充电和发射控制，两根线直接接电磁炮板
//
//   PB5 = CHG_EN：高电平 = 升压模块通电，给电容充电（电磁炮板上 R2 → Q2 → Q1）
//   PB4 = FIRE  ：高电平 = 放电开关打开，电容经线圈放电（电磁炮板上 R20 → Q8 → Q9）
//   电压检测（PA1）暂时不接，所以充电按时间控制：最多充 COIL_CHARGE_MAX_MS。
//
// 安全：
//   PB4 复位后默认是调试口 NJTRST，内部带上拉（高电平）。CoilInit() 必须在 main() 的第一行调用，
//   尽快把两个脚改成推挽输出并拉低，同时关掉上拉。建议电磁炮板上 Q8 基极下拉电阻（R21）用 2.2 kΩ，
//   这样复位、烧录期间 PB4 被内部上拉时 Q8 也打不开。烧录、调试时先断开电磁炮电源。
//   一次发射：先关充电 → 等 COIL_GAP_MS → FIRE 高 COIL_PULSE_MS → FIRE 低 → 冷却 COIL_COOLDOWN_MS。
#ifndef COILGUN_H
#define COILGUN_H
#include <stdint.h>

#define COIL_CHARGE_MAX_MS 3000U   // 最多充 3 s，到时间还没发射就自动停止充电
#define COIL_GAP_MS        5U      // 关掉充电以后等多久再放电
// 线圈通电时间。12-03 临时改成 1000 ms，方便用万用表 / LED 看到 PB4 的信号；
// !!! 1000 ms 只能在断开线圈（或断开电磁炮电源）时测试，正式发射前改回 5 !!!
// 计时都在 1 ms 的 SysTick 中断里做（SysTickHook），完全不阻塞主循环。
#define COIL_PULSE_MS      1000U
#define COIL_COOLDOWN_MS   300U    // 发射后多久之内不能再充电

typedef enum {
    COIL_IDLE = 0,
    COIL_CHARGING,
    COIL_GAP,          // 已断充电，等 COIL_GAP_MS 再放电
    COIL_FIRING,       // 线圈正在通电
    COIL_COOLDOWN,
} CoilState;

void CoilInit(void);               // main() 第一行调用
void CoilManager(void);            // 主循环每圈调用：充电超时、冷却计时
uint8_t CoilStartCharge(void);     // 空闲时开始充电，返回 1；否则返回 0
uint8_t CoilFire(void);            // 正在充电时：立刻断充电，之后由中断打开 / 关闭放电，返回 1；否则返回 0（不阻塞）
void CoilAbort(void);              // 立刻停止充电和放电（断线、低电量、进入哈基米模式等）
uint8_t CoilTakeTimeout(void);     // 充电超时自动停了：返回 1 一次
CoilState CoilGetState(void);
uint8_t CoilIsCharging(void);
const char *CoilStateName(void);
#endif
