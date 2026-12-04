# Bluetooth Servo Control

The pet is driven by an Xbox Wireless Controller. Bluetooth is handled by an ESP32, and the NUCLEO-G474RE turns the controller input into PWM signals for all 10 servos: 8 for the legs and 2 for the disc launcher.

## System overview

```
Xbox controller --Bluetooth--> ESP32-WROOM-32 --UART 115200, 50 Hz--> NUCLEO-G474RE --+-- TIM1 / TIM3: 8 leg servos (hip + knee per leg)
                                (Bluepad32)                                           +-- TIM4: coilgun servo + 1 spare        
```

| Part | Role |
|---|---|
| ESP32 + Bluepad32 | Pairs with the controller, reconnects automatically, and forwards the raw button and stick data every 20 ms. The G474 has no Bluetooth, so the ESP32 acts as a bridge. |
| UART link | Fixed 21-byte frame: header `AA 55`, sequence number, connection status, buttons, D-pad, sticks, triggers, XOR checksum. Defined once in `common/inc/ctrl_frame.h` and shared by both boards. |
| NUCLEO receiver (`radio`) | USART1 interrupt fills a ring buffer; the main loop syncs on the header, checks the checksum, counts lost frames, centers the sticks and applies a dead zone. |
| Servo layer (`pwm`, `servo`) | 50 Hz PWM with 1 µs resolution. Each servo has a calibration entry (center pulse, direction, min/max limits). Moves use an S-curve so joints start and stop smoothly. |
| Gait (`gait`) | Trot gait: diagonal legs move together, half a cycle apart. Stride length follows the left stick; left and right strides differ to turn. |
| Launcher (`launcher`) | Runs the two-servo firing sequence. |

## Controls (current test firmware)

| Input | Action |
|---|---|
| A / B / X | Stand / sit / lie down |
| Y | Calibration mode: select a servo with the D-pad and adjust its pulse with the left stick |
| Hold LB + press RB | Fire one disc |
| Left stick | Walk: up/down sets forward/back speed, left/right turns (trot gait) |

## Safety

- **Link loss:** if no valid frame arrives for 200 ms, or the controller disconnects, all servos hold their position and the launcher is disarmed.
- **Arming interlock:** the launcher fires only on a new RB press while LB is held.
- **No stale commands:** buttons that were held when the link dropped are not treated as new presses after reconnecting.
- **Power:** the servos run on their own 5 V buck converter; the logic boards run on a separate 5 V supply with a common ground, so servo current spikes cannot reset the MCU or the ESP32. Servos are switched on one at a time at startup.

## Progress this week

- Controller pairing and automatic reconnection on the ESP32 work, including through walls.
- ESP32 UART loopback: about 50 valid frames per second with no checksum errors.
- NUCLEO firmware for the receiver, servo layer and launcher builds without warnings; the parser, link timeout and motion logic were tested on a PC with simulated input.
- A single-servo joystick demo (`robot/demo/`) is ready for hardware testing.
- Leg and body parts are being 3D printed.

## Next steps

- Run the control path on the hardware and calibrate all 8 leg servos.
- Tune the trot gait (stride, knee lift, cycle time) on the assembled robot.
- Mount the disc launcher and tune its firing angles.
