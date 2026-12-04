# remote: ESP32 Bluetooth bridge

An ESP32-WROOM-32 (DevKit V1) on the robot pairs with a Bluetooth controller (we use a Nintendo Switch Pro controller) through the Bluepad32 library. It also reads the tail US-100 ultrasonic sensor. Every 20 ms it sends one frame with the controller state and the tail distance to the NUCLEO over UART. The frame format is defined in `common/inc/ctrl_frame.h`.

## Wiring

| ESP32 | Connects to | Note |
|---|---|---|
| GPIO17 (TX2) | NUCLEO PC5 (USART1_RX) | Required, 115200 8N1 |
| GPIO16 (RX2) | NUCLEO PC4 (USART1_TX) | Optional, not used yet |
| GPIO26 (TX1) | Tail US-100 Echo/RX | 9600 8N1 |
| GPIO27 (RX1) | Tail US-100 Trig/TX | |
| 3V3 | Tail US-100 VCC | US-100 jumper cap installed (UART mode) |
| VIN (5 V) | Logic 5 V rail | Do not power it from the NUCLEO 3.3 V pin |
| GND | Common GND | Required |

## Frame (23 bytes, 50 Hz)

| Bytes | Content |
|---|---|
| 0–1 | Header `AA 55` |
| 2 | Sequence number |
| 3 | Status: bit0 = controller connected, bit1 = tail distance valid |
| 4–5 | Buttons |
| 6 | D-pad |
| 7 | Misc buttons |
| 8–15 | Stick axes lx, ly, rx, ry (int16) |
| 16–19 | Triggers brake, throttle (uint16) |
| 20–21 | Tail distance in mm (uint16, 0 = invalid) |
| 22 | XOR of bytes 2–21 |

Multi-byte fields are little-endian. When no controller is connected the bridge still sends frames at 50 Hz with the controller fields set to 0, so the NUCLEO can detect the lost link.

## Files

| Path | Description |
|---|---|
| `esp32_bridge/esp32_bridge.ino` | Bridge firmware (Arduino core + Bluepad32). Flash this one. |

## Pairing

1. Power the ESP32.
2. Put the controller in pairing mode (Switch Pro: hold the small sync button on top until the lights run).
3. The serial monitor (115200) prints `Controller connected`, then one status line per second.

Only the first controller is accepted. Pairing keys are kept, so the controller reconnects automatically after a restart.
