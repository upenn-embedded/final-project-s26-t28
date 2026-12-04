// radio.c：帧同步状态机 + 校验 + 断线检测 + 摇杆中点标定和死区

#include <string.h>
#include "sys.h"
#include "usart1.h"
#include "radio.h"

#define CAL_FRAMES        16    // 用多少帧求摇杆中点
#define CAL_MAX_OFFSET    120   // 求出的中点超过这个值，说明标定时摇杆被推着，放弃标定

static uint8_t frame[CTRL_FRAME_LEN];
static uint8_t idx = 0;

static uint8_t seq_valid = 0;
static uint8_t last_seq = 0;
static RadioStats stats;

static uint32_t last_ok_ms = 0;
static uint8_t have_frame = 0;
static uint8_t pad_connected = 0;   // 最近一帧里的 status bit0
static uint8_t link_ok = 0;
static uint8_t evt_link_lost = 0;

static int16_t raw_lx, raw_ly, raw_rx, raw_ry;
static uint16_t cur_buttons, prev_buttons, pressed_acc;
static uint8_t cur_dpad, prev_dpad, dpad_acc;
static uint16_t cur_brake, cur_throttle;
static uint16_t tail_mm = 0;     // 尾部 US-100 距离（mm），0 = 无效；ESP32 测好放在帧里发过来

static int16_t center[4];           // lx ly rx ry 的中点
static int32_t cal_sum[4];
static uint8_t cal_count = CAL_FRAMES;   // = CAL_FRAMES 表示没有在标定

static void
StartCalibration(void)
{
    memset(cal_sum, 0, sizeof(cal_sum));
    cal_count = 0;
}

static void
FeedCalibration(void)
{
    if (cal_count >= CAL_FRAMES) {
        return;
    }
    cal_sum[0] += raw_lx;
    cal_sum[1] += raw_ly;
    cal_sum[2] += raw_rx;
    cal_sum[3] += raw_ry;
    cal_count++;
    if (cal_count == CAL_FRAMES) {
        for (int i = 0; i < 4; i++) {
            int32_t c = cal_sum[i] / CAL_FRAMES;
            center[i] = (c > CAL_MAX_OFFSET || c < -CAL_MAX_OFFSET) ? 0 : (int16_t) c;
        }
    }
}

// 去中点、死区、重新拉伸到 -512..512
static int16_t
Shape(int16_t raw, int16_t c)
{
    int32_t v = (int32_t) raw - c;
    if (v > -RADIO_DEADZONE && v < RADIO_DEADZONE) {
        return 0;
    }
    v = (v > 0) ? v - RADIO_DEADZONE : v + RADIO_DEADZONE;
    v = v * RADIO_AXIS_MAX / (RADIO_AXIS_MAX - RADIO_DEADZONE);
    if (v > RADIO_AXIS_MAX) {
        v = RADIO_AXIS_MAX;
    }
    if (v < -RADIO_AXIS_MAX) {
        v = -RADIO_AXIS_MAX;
    }
    return (int16_t) v;
}

// 一帧通过校验后调用
static void
HandleFrame(void)
{
    uint8_t seq = frame[CTRL_IDX_SEQ];
    if (seq_valid) {
        stats.lost += (uint8_t) (seq - last_seq - 1U);   // 序号不连续说明中间丢了帧
    }
    last_seq = seq;
    seq_valid = 1;
    stats.ok++;

    last_ok_ms = SysMillis();
    have_frame = 1;

    uint8_t was_connected = pad_connected;
    pad_connected = (frame[CTRL_IDX_STATUS] & CTRL_STATUS_CONNECTED) ? 1 : 0;

    cur_buttons = (uint16_t) CtrlGet16(&frame[CTRL_IDX_BUTTONS]);
    cur_dpad = frame[CTRL_IDX_DPAD];
    raw_lx = CtrlGet16(&frame[CTRL_IDX_LX]);
    raw_ly = CtrlGet16(&frame[CTRL_IDX_LY]);
    raw_rx = CtrlGet16(&frame[CTRL_IDX_RX]);
    raw_ry = CtrlGet16(&frame[CTRL_IDX_RY]);
    cur_brake = (uint16_t) CtrlGet16(&frame[CTRL_IDX_BRAKE]);
    cur_throttle = (uint16_t) CtrlGet16(&frame[CTRL_IDX_THROTTLE]);
    tail_mm = (frame[CTRL_IDX_STATUS] & CTRL_STATUS_TAIL_OK) ? (uint16_t) CtrlGet16(&frame[CTRL_IDX_TAIL_MM]) : 0;

    if (!pad_connected) {
        cur_buttons = 0;
        cur_dpad = 0;
    } else if (!was_connected) {
        StartCalibration();        // 手柄刚连上：重新求摇杆中点
        prev_buttons = cur_buttons;   // 连上那一刻已经按着的键不算新按下
        prev_dpad = cur_dpad;
    }
    FeedCalibration();

    pressed_acc |= cur_buttons & (uint16_t) ~prev_buttons;
    dpad_acc |= cur_dpad & (uint8_t) ~prev_dpad;
    prev_buttons = cur_buttons;
    prev_dpad = cur_dpad;
}

// 帧同步状态机：先找 AA，再找 55，然后收满 21 字节再校验
static void
ParseByte(uint8_t b)
{
    if (idx == 0) {
        if (b == CTRL_FRAME_HEAD0) {
            frame[idx++] = b;
        }
        return;
    }
    if (idx == 1) {
        if (b == CTRL_FRAME_HEAD1) {
            frame[idx++] = b;
        } else {
            idx = (b == CTRL_FRAME_HEAD0) ? 1 : 0;   // AA AA 55 这种情况，第二个 AA 才是帧头
        }
        return;
    }
    frame[idx++] = b;
    if (idx < CTRL_FRAME_LEN) {
        return;
    }
    idx = 0;
    if (CtrlFrameXor(frame) != frame[CTRL_IDX_XOR]) {
        stats.bad++;
        return;
    }
    HandleFrame();
}

void
RadioInit(void)
{
    memset(&stats, 0, sizeof(stats));
    Usart1Init(CTRL_FRAME_BAUD);
}

void
RadioManager(void)
{
    uint8_t b;
    while (Usart1ReadByte(&b)) {
        ParseByte(b);
    }
    if (Usart1TakeOverflow()) {
        stats.overflow++;
    }

    uint8_t ok = have_frame && pad_connected && (SysMillis() - last_ok_ms <= RADIO_TIMEOUT_MS);
    if (link_ok && !ok) {
        evt_link_lost = 1;
        pressed_acc = 0;
        dpad_acc = 0;
    }
    if (!ok) {
        // 断线后再连上要重新判断“新按下”，避免把断线前按着的键当成新命令
        prev_buttons = 0xFFFF;
        prev_dpad = 0xFF;
    }
    link_ok = ok;
}

uint8_t
RadioLinkOk(void)
{
    return link_ok;
}

uint8_t
RadioTakeLinkLost(void)
{
    if (evt_link_lost) {
        evt_link_lost = 0;
        return 1;
    }
    return 0;
}

void
RadioGetInput(RadioInput *in)
{
    memset(in, 0, sizeof(*in));
    if (!link_ok || cal_count < CAL_FRAMES) {   // 断线或者中点还没标定完，一律输出 0
        return;
    }
    in->buttons = cur_buttons;
    in->dpad = cur_dpad;
    in->lx = Shape(raw_lx, center[0]);
    in->ly = (int16_t) -Shape(raw_ly, center[1]);   // 翻转：向上推为正
    in->rx = Shape(raw_rx, center[2]);
    in->ry = (int16_t) -Shape(raw_ry, center[3]);
    in->brake = cur_brake;
    in->throttle = cur_throttle;
}

uint16_t
RadioTakePressed(void)
{
    uint16_t p = link_ok ? pressed_acc : 0;
    pressed_acc = 0;
    return p;
}

uint8_t
RadioTakeDpadPressed(void)
{
    uint8_t p = link_ok ? dpad_acc : 0;
    dpad_acc = 0;
    return p;
}

void
RadioGetStats(RadioStats *st)
{
    *st = stats;
}

uint16_t
RadioTailMm(void)
{
    if (!have_frame || SysMillis() - last_ok_ms > RADIO_TIMEOUT_MS) {
        return 0;   // ESP32 没在发帧：距离当作无效
    }
    return tail_mm;
}
