# remote: ESP32 Bluetooth bridge

An ESP32-WROOM-32 (DevKit V1) on the robot pairs with the Xbox Wireless Controller using the Bluepad32 library and forwards the raw controller data to the NUCLEO over UART. The frame format is defined in `common/inc/ctrl_frame.h`.

## Wiring

| ESP32 | NUCLEO-G474RE | Note |
|---|---|---|
| GPIO17 (TX2) | PC5 (USART1_RX) | Required |
| GPIO16 (RX2) | PC4 (USART1_TX) | Optional, for data sent back later |
| GND | GND | Required |
| VIN (5 V) | Logic 5 V rail | Do not power it from the NUCLEO 3.3 V pin |

## Files

| Path | Description |
|---|---|
| `arduino_test/bp32_uart_test/` | Arduino test sketch. Sends one frame every 20 ms. With GPIO16 and GPIO17 shorted, it also checks its own frames (loopback test). Pairing keys are kept, so the controller reconnects automatically. |

## Pairing

1. Power the ESP32.
2. Hold the pair button on top of the Xbox controller until the Xbox button flashes quickly.
3. The serial monitor prints `Controller connected`.

Only the first controller is accepted.

## Planned

- Port the sketch to ESP-IDF. The frame format stays the same.
