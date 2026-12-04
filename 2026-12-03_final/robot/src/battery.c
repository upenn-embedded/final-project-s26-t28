// battery.c：电池电压 → 电量百分比和状态

#include "sys.h"
#include "adc1.h"
#include "battery.h"

#define BATT_PIN     0      // PA0
#define BATT_CHANNEL 1      // ADC1_IN1
#define R_TOP        100    // kΩ
#define R_BOTTOM     47
#define VREF_MV      3300
// 校准：用万用表量电池电压，和串口打印的比一下，按比例改这两个数（例如实测 7.50、打印 7.38 → 750 / 738）
#define CAL_NUM      1000
#define CAL_DEN      1000

#define SAMPLE_MS    200
#define LOW_MV       6900   // 3.45 V × 2
#define CRITICAL_MV  6500   // 3.25 V × 2
#define NONE_MV      3000
#define HYST_MV      150    // 状态往回变（变好）时要多回升这么多，避免来回跳

static uint8_t adc_ok = 0;
static uint32_t sample_t = 0;
static int32_t filt_mv = -1;   // -1 = 还没有读数
static BattState state = BATT_NONE;

static const char *const state_name[] = {"none", "ok", "LOW", "CRITICAL"};

// 每节锂电池的静置电压 → 剩余电量（粗略）
static const uint16_t cell_mv[] = {3000, 3300, 3500, 3600, 3700, 3750, 3800, 3900, 4000, 4100, 4200};
static const uint8_t cell_pct[] = {0, 5, 10, 20, 35, 45, 55, 70, 80, 90, 100};

static int32_t
ReadMillivolts(void)
{
    uint32_t sum = 0;
    for (uint8_t i = 0; i < 8; i++) {
        uint16_t raw = Adc1Read(BATT_CHANNEL);
        if (raw == 0xFFFF) {
            return -1;
        }
        sum += raw;
    }
    // PA0 电压 = raw / 4095 × 3.3 V；电池 = PA0 × (100 + 47) / 47
    int64_t mv = (int64_t) sum * VREF_MV * (R_TOP + R_BOTTOM) / (8LL * 4095 * R_BOTTOM);
    return (int32_t) (mv * CAL_NUM / CAL_DEN);
}

void
BatteryInit(void)
{
    Adc1EnablePin(BATT_PIN);
    adc_ok = Adc1Init();
    int32_t mv = adc_ok ? ReadMillivolts() : -1;
    filt_mv = mv;
    sample_t = SysMillis();
}

static void
UpdateState(void)
{
    int32_t v = filt_mv;
    BattState s;
    if (v < NONE_MV) {
        s = BATT_NONE;
    } else if (v < CRITICAL_MV) {
        s = BATT_CRITICAL;
    } else if (v < LOW_MV) {
        s = BATT_LOW;
    } else {
        s = BATT_OK;
    }
    // 迟滞：从 LOW / CRITICAL 变回更好的状态，要多回升 HYST_MV
    if (state == BATT_CRITICAL && s > BATT_CRITICAL && s != BATT_NONE && v < CRITICAL_MV + HYST_MV) {
        s = BATT_CRITICAL;
    }
    if (state == BATT_LOW && s == BATT_OK && v < LOW_MV + HYST_MV) {
        s = BATT_LOW;
    }
    state = s;
}

void
BatteryManager(void)
{
    if (!adc_ok || SysMillis() - sample_t < SAMPLE_MS) {
        return;
    }
    sample_t = SysMillis();
    int32_t mv = ReadMillivolts();
    if (mv < 0) {
        return;
    }
    if (filt_mv < 0 || mv < NONE_MV || filt_mv < NONE_MV) {
        filt_mv = mv;   // 第一次读数，或刚接上 / 拔掉电池：直接跳过去
    } else {
        filt_mv += (mv - filt_mv) / 8;   // 慢速滤波，时间常数约 1.6 s
    }
    UpdateState();
}

uint16_t
BatteryMillivolts(void)
{
    return (uint16_t) (filt_mv < 0 ? 0 : filt_mv);
}

uint8_t
BatteryPercent(void)
{
    int32_t cell = (filt_mv < 0 ? 0 : filt_mv) / 2;
    const uint8_t n = sizeof cell_mv / sizeof cell_mv[0];
    if (cell <= cell_mv[0]) {
        return 0;
    }
    for (uint8_t i = 1; i < n; i++) {
        if (cell <= cell_mv[i]) {
            return (uint8_t) (cell_pct[i - 1] + (cell - cell_mv[i - 1]) * (cell_pct[i] - cell_pct[i - 1]) / (cell_mv[i] - cell_mv[i - 1]));
        }
    }
    return 100;
}

BattState
BatteryState(void)
{
    return state;
}

const char *
BatteryStateName(void)
{
    return state_name[state];
}
