// esp32_bridge.ino：DogX 的 ESP32 蓝牙桥（正式版，Arduino + Bluepad32）
//
// 功能
//   1. 用 Bluepad32 连接一个蓝牙手柄（Switch Pro / Xbox 等），只认第一个连上的。
//   2. 每 100 ms 读一次尾部 US-100 的距离（UART 模式，不阻塞）。
//   3. 每 20 ms（50 Hz）把手柄数据和尾部距离打成一帧，经 UART2 发给 NUCLEO。
//   保留配对信息，手柄重启后自动回连。在 USB 串口监视器里发送 f 可清除配对信息，重新配对。
//
// 接线
//   GPIO17 (TX2) -> NUCLEO PC5 (USART1_RX)，115200 8N1（必须）
//   GPIO16 (RX2) <- NUCLEO PC4 (USART1_TX)（可选，目前不用）
//   GPIO26 (TX1) -> 尾部 US-100 Echo/RX，9600 8N1
//   GPIO27 (RX1) <- 尾部 US-100 Trig/TX
//   US-100 接 ESP32 的 3V3，背面跳线帽插上（UART 模式）；ESP32 由逻辑 5 V 接 VIN 供电，所有 GND 相连
//
// 帧格式（23 字节，定义见 common/inc/ctrl_frame.h，两边必须一致）
//   AA 55 | 序号 | 状态 | buttons(2) | dpad | misc | lx ly rx ry(各 2) | brake throttle(各 2) | 尾部距离 mm(2) | 异或校验
//   多字节为小端；状态 bit0 = 手柄已连接，bit1 = 尾部距离有效；校验 = 第 2 到 21 字节异或。
//   手柄没连时照样按 50 Hz 发帧，手柄字段全为 0，尾部距离照常填。

#include <Bluepad32.h>

#define FRAME_HEAD0       0xAA
#define FRAME_HEAD1       0x55
#define FRAME_LEN         23
#define FRAME_PERIOD_MS   20       // 50 Hz
#define STATUS_CONNECTED  0x01
#define STATUS_TAIL_OK    0x02

#define LINK_BAUD         115200
#define LINK_RX_PIN       16
#define LINK_TX_PIN       17

#define SONAR_BAUD        9600
#define SONAR_TX_PIN      26       // -> US-100 Echo/RX
#define SONAR_RX_PIN      27       // <- US-100 Trig/TX
#define SONAR_PERIOD_MS   100      // 每 100 ms 测一次
#define SONAR_TIMEOUT_MS  60       // 发出 0x55 后 60 ms 收不到 2 字节算失败
#define SONAR_MAX_MM      4500     // 量程约 4.5 m，超出当作无效

#define LOG_PERIOD_MS     1000     // USB 串口状态打印周期

ControllerPtr pad = nullptr;       // 只用第一个连上的手柄

uint8_t  frame[FRAME_LEN];
uint8_t  seq = 0;
uint32_t frame_t = 0;
uint32_t frames_sent = 0;

bool     sonar_waiting = false;
uint8_t  sonar_buf[2];
uint8_t  sonar_n = 0;
uint32_t sonar_t = 0;
uint16_t sonar_mm = 0;
bool     sonar_ok = false;
uint32_t sonar_timeouts = 0;

uint32_t log_t = 0;

// ---------------------------------------------------------------- 手柄回调
void onConnectedController(ControllerPtr ctl)
{
    if (pad == nullptr) {
        pad = ctl;
        ControllerProperties prop = ctl->getProperties();
        Serial.printf("Controller connected: %s, VID=0x%04x, PID=0x%04x\n",
                      ctl->getModelName().c_str(), prop.vendor_id, prop.product_id);
    } else {
        Serial.println("Another controller is already connected, ignored");
    }
}

void onDisconnectedController(ControllerPtr ctl)
{
    if (ctl == pad) {
        pad = nullptr;
        Serial.println("Controller disconnected");
    }
}

// ---------------------------------------------------------------- 尾部 US-100
static void SonarUpdate(uint32_t now)
{
    if (!sonar_waiting) {
        if (now - sonar_t < SONAR_PERIOD_MS) {
            return;
        }
        while (Serial1.available() > 0) {      // 丢掉上次多余的字节
            Serial1.read();
        }
        Serial1.write(0x55);                   // 触发一次测距
        sonar_waiting = true;
        sonar_n = 0;
        sonar_t = now;
        return;
    }
    while (sonar_n < 2 && Serial1.available() > 0) {
        sonar_buf[sonar_n++] = (uint8_t)Serial1.read();
    }
    if (sonar_n == 2) {
        uint16_t d = ((uint16_t)sonar_buf[0] << 8) | sonar_buf[1];   // 高字节在前
        sonar_ok = (d > 0 && d <= SONAR_MAX_MM);
        if (sonar_ok) {
            sonar_mm = d;
        }
        sonar_waiting = false;
    } else if (now - sonar_t >= SONAR_TIMEOUT_MS) {
        sonar_ok = false;
        sonar_timeouts++;
        sonar_waiting = false;
    }
}

// ---------------------------------------------------------------- 数据帧
static void Put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFF);   // 小端
    p[1] = (uint8_t)(v >> 8);
}

static uint8_t FrameXor(const uint8_t *f)
{
    uint8_t x = 0;
    for (int i = 2; i < FRAME_LEN - 1; i++) {
        x ^= f[i];
    }
    return x;
}

static bool PadReady(void)
{
    return pad != nullptr && pad->isConnected() && pad->isGamepad();
}

static void BuildFrame(uint8_t *f)
{
    memset(f, 0, FRAME_LEN);
    f[0] = FRAME_HEAD0;
    f[1] = FRAME_HEAD1;
    f[2] = seq++;
    if (PadReady()) {
        f[3] |= STATUS_CONNECTED;
        Put16(&f[4], pad->buttons());
        f[6] = pad->dpad();
        f[7] = (uint8_t)pad->miscButtons();
        Put16(&f[8],  (uint16_t)(int16_t)pad->axisX());
        Put16(&f[10], (uint16_t)(int16_t)pad->axisY());
        Put16(&f[12], (uint16_t)(int16_t)pad->axisRX());
        Put16(&f[14], (uint16_t)(int16_t)pad->axisRY());
        Put16(&f[16], (uint16_t)pad->brake());
        Put16(&f[18], (uint16_t)pad->throttle());
    }
    if (sonar_ok) {
        f[3] |= STATUS_TAIL_OK;
        Put16(&f[20], sonar_mm);
    }
    f[FRAME_LEN - 1] = FrameXor(f);
}

// ---------------------------------------------------------------- 主程序
void setup()
{
    Serial.begin(115200);
    Serial2.begin(LINK_BAUD, SERIAL_8N1, LINK_RX_PIN, LINK_TX_PIN);
    Serial1.begin(SONAR_BAUD, SERIAL_8N1, SONAR_RX_PIN, SONAR_TX_PIN);
    Serial.printf("DogX ESP32 bridge, Bluepad32 %s\n", BP32.firmwareVersion());
    BP32.setup(&onConnectedController, &onDisconnectedController);
    BP32.enableVirtualDevice(false);
    // 不调用 BP32.forgetBluetoothKeys()：保留配对信息，手柄重启后自动回连
}

void loop()
{
    BP32.update();                             // 拉取最新手柄数据
    uint32_t now = millis();

    // 串口监视器里发一个 f：清除保存的配对信息，然后让手柄重新配对
    while (Serial.available() > 0) {
        char c = (char)Serial.read();
        if (c == 'f' || c == 'F') {
            BP32.forgetBluetoothKeys();
            Serial.println("Bluetooth keys cleared. Put the controller in pairing mode now.");
        }
    }
    SonarUpdate(now);

    if (now - frame_t >= FRAME_PERIOD_MS) {
        frame_t = now;
        BuildFrame(frame);
        Serial2.write(frame, FRAME_LEN);
        frames_sent++;
    }

    if (now - log_t >= LOG_PERIOD_MS) {        // 每秒一行状态
        log_t = now;
        Serial.printf("pad=%d frames=%lu | tail ok=%d d=%umm timeouts=%lu\n",
                      PadReady(), (unsigned long)frames_sent,
                      sonar_ok, sonar_mm, (unsigned long)sonar_timeouts);
    }

    delay(1);                                  // 让出 CPU 给蓝牙任务
}
