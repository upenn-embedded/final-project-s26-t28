# Bluetooth Joystick Servo Demo

This week we connected the full control path for one servo: an Xbox controller drives an SG92R servo on the NUCLEO-G474RE over Bluetooth.

## How it works

```
Xbox controller --Bluetooth--> ESP32 (Bluepad32) --UART 115200--> NUCLEO-G474RE --PWM 50 Hz--> SG92R servo
```

- **ESP32 bridge:** runs Bluepad32 to read the controller. Every 20 ms it sends one fixed-length frame (header `AA 55`, sequence number, connection status, buttons, sticks, triggers, XOR checksum; 21 bytes at the time of this demo, 23 bytes now that the tail distance was added). The frame format is in `common/inc/ctrl_frame.h`.
- **NUCLEO receiver:** USART1 (PC5) receives bytes in an interrupt into a ring buffer. The main loop finds the frame header, checks the checksum, centers the sticks and applies a dead zone.
- **Link safety:** if no valid frame arrives for 200 ms, or the controller disconnects, the servo holds its position.
- **Servo output:** TIM1 generates a 50 Hz PWM with 1 µs resolution. A pulse of 1500 µs is the center position.

## Demo behavior

| Input | Servo |
|---|---|
| Left stick forward | Turns one way; the further you push, the faster it turns (up to about 120°/s) |
| Left stick back | Turns the other way |
| Release the stick | Stops and holds its angle |
| A button | Returns to center |

The angle is limited to ±80° from center.

## Wiring

| Signal | NUCLEO pin |
|---|---|
| Servo signal (orange) | PA8 (Arduino D7) |
| Servo power (red) / ground (brown) | 5V / GND |
| ESP32 GPIO17 (TX2) | PC5 (Arduino D0) |
| ESP32 GND | GND |

## Files

- `robot/demo/joystick_servo_demo.c`: demo main program. Build it in place of `robot/src/main.c`, together with the `sys`, `pwm`, `servo`, `usart1`, `radio` and `debug` modules.
- `remote/esp32_bridge/`: ESP32 bridge sketch.

## Status

- Controller pairing and reconnect on the ESP32: working; the link works through walls.
- ESP32 UART loopback test: about 50 valid frames per second, no checksum errors.
- NUCLEO firmware: builds without warnings. The frame parser, link timeout and servo motion logic were tested on a PC with simulated input.
- Next: run the demo on the hardware, then calibrate all 8 leg servos and start the gait.
