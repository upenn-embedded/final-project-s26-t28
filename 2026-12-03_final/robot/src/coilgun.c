// coilgun.c：电磁炮控制，寄存器直接操作 GPIOB（PB4 FIRE，PB5 CHG_EN），说明见 coilgun.h
//
// 完全不阻塞：按下发射后，“断充电 → 等 COIL_GAP_MS → 放电 COIL_PULSE_MS → 断放电”这一串
// 由 1 ms 的 SysTick 中断（SysTickHook）推进，主循环不用等，计时精度 1 ms。

#include "stm32g4xx.h"
#include "sys.h"
#include "coilgun.h"

#define PIN_FIRE 4U   // PB4
#define PIN_CHG  5U   // PB5

static volatile CoilState state = COIL_IDLE;
static volatile uint32_t state_t = 0;    // 进入当前状态的时间（ms）
static volatile uint8_t timeout_flag = 0;

static inline void
ChargeOn(void)
{
    GPIOB->BSRR = 1UL << PIN_CHG;
}

static inline void
ChargeOff(void)
{
    GPIOB->BSRR = 1UL << (PIN_CHG + 16U);
}

static inline void
FireOn(void)
{
    GPIOB->BSRR = 1UL << PIN_FIRE;
}

static inline void
FireOff(void)
{
    GPIOB->BSRR = 1UL << (PIN_FIRE + 16U);
}

void
CoilInit(void)
{
    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOBEN;
    (void) RCC->AHB2ENR;
    // 先写低电平，再改成输出，避免切换的一瞬间输出高
    GPIOB->BSRR = (1UL << (PIN_FIRE + 16U)) | (1UL << (PIN_CHG + 16U));
    GPIOB->OTYPER &= ~((1UL << PIN_FIRE) | (1UL << PIN_CHG));                       // 推挽
    GPIOB->PUPDR &= ~((3UL << (PIN_FIRE * 2U)) | (3UL << (PIN_CHG * 2U)));          // 关掉 PB4 默认的 NJTRST 上拉
    GPIOB->PUPDR |= (2UL << (PIN_FIRE * 2U)) | (2UL << (PIN_CHG * 2U));             // 加下拉，输出关掉时也保持低
    GPIOB->MODER = (GPIOB->MODER & ~((3UL << (PIN_FIRE * 2U)) | (3UL << (PIN_CHG * 2U))))
                 | (1UL << (PIN_FIRE * 2U)) | (1UL << (PIN_CHG * 2U));              // 通用输出
    state = COIL_IDLE;
    timeout_flag = 0;
}

// SysTick 中断里每 1 ms 调用一次：推进“等待 → 放电 → 断开”
void
SysTickHook(void)
{
    uint32_t now = SysMillis();
    if (state == COIL_GAP && now - state_t >= COIL_GAP_MS) {
        FireOn();                // 放电：线圈通电
        state = COIL_FIRING;
        state_t = now;
    } else if (state == COIL_FIRING && now - state_t >= COIL_PULSE_MS) {
        FireOff();               // 断开放电，线圈剩余电流经续流二极管衰减
        state = COIL_COOLDOWN;
        state_t = now;
    }
}

uint8_t
CoilStartCharge(void)
{
    if (state != COIL_IDLE) {
        return 0;
    }
    FireOff();
    ChargeOn();
    state_t = SysMillis();
    state = COIL_CHARGING;
    return 1;
}

uint8_t
CoilFire(void)
{
    if (state != COIL_CHARGING) {
        return 0;
    }
    ChargeOff();                 // 先断掉充电，放电由 SysTickHook 在 COIL_GAP_MS 后打开
    state_t = SysMillis();
    state = COIL_GAP;
    return 1;
}

void
CoilAbort(void)
{
    __disable_irq();             // 和 SysTickHook 互斥，免得中断刚好又把 FIRE 打开
    ChargeOff();
    FireOff();
    if (state != COIL_COOLDOWN) {
        state = COIL_IDLE;
    }
    __enable_irq();
}

void
CoilManager(void)
{
    uint32_t now = SysMillis();
    if (state == COIL_CHARGING && now - state_t >= COIL_CHARGE_MAX_MS) {
        ChargeOff();
        state = COIL_IDLE;
        timeout_flag = 1;
    } else if (state == COIL_COOLDOWN && now - state_t >= COIL_COOLDOWN_MS) {
        state = COIL_IDLE;
    }
}

uint8_t
CoilTakeTimeout(void)
{
    uint8_t f = timeout_flag;
    timeout_flag = 0;
    return f;
}

CoilState
CoilGetState(void)
{
    return state;
}

uint8_t
CoilIsCharging(void)
{
    return state == COIL_CHARGING;
}

const char *
CoilStateName(void)
{
    switch (state) {
    case COIL_CHARGING: return "charging";
    case COIL_GAP: return "gap";
    case COIL_FIRING: return "firing";
    case COIL_COOLDOWN: return "cooldown";
    default: return "idle";
    }
}
