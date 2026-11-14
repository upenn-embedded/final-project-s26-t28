// ESP32 蓝牙桥测试程序（Arduino + Bluepad32，仅用于验证，正式版改用 ESP-IDF 编写）
// 功能：读取手柄数据，每 20 ms 通过 UART2（GPIO17 发送 / GPIO16 接收）发出一帧 21 字节数据
// 帧格式：AA 55 | 序号 | 状态 | buttons(2) | dpad | misc | lx ly rx ry(各 2) | brake throttle(各 2) | 异或校验
// 多字节数据为小端；状态 bit0 = 手柄已连接；校验 = 第 2 到 19 字节异或
// 回环测试：用一根杜邦线短接 GPIO16(RX2) 和 GPIO17(TX2)，程序会把自己发出的帧收回来校验

#include <Bluepad32.h>

#define FRAME_HEAD0        0xAA
#define FRAME_HEAD1        0x55
#define FRAME_LEN          21
#define FRAME_PERIOD_MS    20      // 发送周期 20 ms，即 50 Hz
#define UART_BAUD          115200
#define UART_RX_PIN        16
#define UART_TX_PIN        17
#define TX_PRINT_EVERY_N   10      // 每 10 帧打印一次发送内容（5 Hz），避免刷屏
#define STAT_PERIOD_MS     1000    // 接收统计打印周期

ControllerPtr ctl_main = nullptr;  // 只使用第一个连上的手柄

uint8_t  tx_frame[FRAME_LEN];
uint8_t  tx_seq = 0;
uint32_t tx_last_ms = 0;
uint32_t tx_count = 0;

uint8_t  rx_buf[FRAME_LEN];
uint8_t  rx_idx = 0;
uint8_t  rx_last_seq = 0;
bool     rx_seq_valid = false;
uint32_t rx_ok = 0;
uint32_t rx_bad = 0;
uint32_t rx_lost = 0;
uint32_t stat_last_ms = 0;

// ---------------------------------------------------------------- 手柄回调
void onConnectedController(ControllerPtr ctl)
{
    if (ctl_main == nullptr) {
        ctl_main = ctl;
        ControllerProperties prop = ctl->getProperties();
        Serial.printf("Controller connected: %s, VID=0x%04x, PID=0x%04x\n",
                      ctl->getModelName().c_str(), prop.vendor_id, prop.product_id);
    } else {
        Serial.println("Another controller is already connected, ignored");
    }
}

void onDisconnectedController(ControllerPtr ctl)
{
    if (ctl == ctl_main) {
        ctl_main = nullptr;
        Serial.println("Controller disconnected");
    }
}

// ---------------------------------------------------------------- 发送
static void Put16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFF);   // 低字节在前（小端）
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

static void BuildFrame(uint8_t *f, uint8_t seq)
{
    memset(f, 0, FRAME_LEN);
    f[0] = FRAME_HEAD0;
    f[1] = FRAME_HEAD1;
    f[2] = seq;
    if (ctl_main != nullptr && ctl_main->isConnected() && ctl_main->isGamepad()) {
        f[3] = 0x01;                                          // 手柄已连接
        Put16(&f[4], ctl_main->buttons());
        f[6] = ctl_main->dpad();
        f[7] = (uint8_t)ctl_main->miscButtons();
        Put16(&f[8],  (uint16_t)(int16_t)ctl_main->axisX());
        Put16(&f[10], (uint16_t)(int16_t)ctl_main->axisY());
        Put16(&f[12], (uint16_t)(int16_t)ctl_main->axisRX());
        Put16(&f[14], (uint16_t)(int16_t)ctl_main->axisRY());
        Put16(&f[16], (uint16_t)ctl_main->brake());
        Put16(&f[18], (uint16_t)ctl_main->throttle());
    }
    // 手柄未连接时其余字段全为 0，状态位为 0，NUCLEO 据此停止动作
    f[FRAME_LEN - 1] = FrameXor(f);
}

static void SendFrame(void)
{
    BuildFrame(tx_frame, tx_seq++);
    Serial2.write(tx_frame, FRAME_LEN);
    tx_count++;
    if (tx_count % TX_PRINT_EVERY_N == 0) {
        Serial.print("TX:");
        for (int i = 0; i < FRAME_LEN; i++) {
            Serial.printf(" %02X", tx_frame[i]);
        }
        Serial.println();
    }
}

// ---------------------------------------------------------------- 接收（回环测试用，逻辑与 NUCLEO 端一致）
static int16_t Get16(const uint8_t *p)
{
    return (int16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static void ParseByte(uint8_t b)
{
    if (rx_idx == 0) {                         // 找帧头第 1 字节
        if (b == FRAME_HEAD0) {
            rx_buf[rx_idx++] = b;
        }
        return;
    }
    if (rx_idx == 1) {                         // 找帧头第 2 字节
        if (b == FRAME_HEAD1) {
            rx_buf[rx_idx++] = b;
        } else {
            rx_idx = (b == FRAME_HEAD0) ? 1 : 0;
        }
        return;
    }
    rx_buf[rx_idx++] = b;
    if (rx_idx < FRAME_LEN) {
        return;
    }
    rx_idx = 0;                                // 收满一帧
    if (FrameXor(rx_buf) != rx_buf[FRAME_LEN - 1]) {
        rx_bad++;
        return;
    }
    if (rx_seq_valid) {
        rx_lost += (uint8_t)(rx_buf[2] - rx_last_seq - 1);   // 序号不连续即为丢帧
    }
    rx_last_seq = rx_buf[2];
    rx_seq_valid = true;
    rx_ok++;
}

static void PrintRxStat(void)
{
    if (rx_ok == 0 && rx_bad == 0) {
        return;                                // 没接回环线时不打印
    }
    Serial.printf("RX ok=%lu bad=%lu lost=%lu | status=%u btn=0x%04X lx=%d ly=%d brake=%u throttle=%u\n",
                  (unsigned long)rx_ok, (unsigned long)rx_bad, (unsigned long)rx_lost,
                  rx_buf[3], (uint16_t)Get16(&rx_buf[4]), Get16(&rx_buf[8]), Get16(&rx_buf[10]),
                  (uint16_t)Get16(&rx_buf[16]), (uint16_t)Get16(&rx_buf[18]));
}

// ---------------------------------------------------------------- 主程序
void setup()
{
    Serial.begin(115200);
    Serial2.begin(UART_BAUD, SERIAL_8N1, UART_RX_PIN, UART_TX_PIN);
    Serial.printf("Firmware: %s\n", BP32.firmwareVersion());
    BP32.setup(&onConnectedController, &onDisconnectedController);
    BP32.enableVirtualDevice(false);
    // 不调用 BP32.forgetBluetoothKeys()：保留配对信息，手柄重启后可自动回连
}

void loop()
{
    BP32.update();                             // 拉取最新手柄数据

    uint32_t now = millis();
    if (now - tx_last_ms >= FRAME_PERIOD_MS) {
        tx_last_ms = now;
        SendFrame();
    }

    while (Serial2.available() > 0) {
        ParseByte((uint8_t)Serial2.read());
    }

    if (now - stat_last_ms >= STAT_PERIOD_MS) {
        stat_last_ms = now;
        PrintRxStat();
    }

    delay(1);                                  // 让出 CPU 给蓝牙任务
}
