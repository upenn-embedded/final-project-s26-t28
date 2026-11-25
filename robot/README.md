# robot: NUCLEO-G474RE robot firmware

## Rules

- Bare-metal, register-level C. No HAL, LL or CubeMX-generated code.
- Code comments are in Chinese for now. All source files use UTF-8 (Keil defaults to GBK; change it to UTF-8 in the settings).
- Functions use `PascalCase`. Each module exposes `XxxInit()` and `XxxManager()`. Macros are `UPPER_CASE`, variables are `snake_case`.
- Interrupt handlers only read data and set flags (one `volatile uint8_t` per event). All processing happens in the main loop.
- Module-internal variables are `static` and are accessed only through functions.
- Parts written with AI help are logged in `AI_USAGE.md` at the repository root.
- Headers go in `inc/`, sources in `src/`.

## Build and flash

The code uses ST's CMSIS device header `stm32g4xx.h` (register definitions only) and ST's startup files `startup_stm32g474xx.s` and `system_stm32g4xx.c`, all from ST's cmsis_device_g4 package. They can go in `reference/`, which is ignored by git:

```
git clone --depth 1 https://github.com/STMicroelectronics/cmsis_device_g4.git reference/cmsis_device_g4
git clone --depth 1 https://github.com/ARM-software/CMSIS_5.git reference/CMSIS_5
```

In Keil or STM32CubeIDE, add the files in `src/` and the two startup files, add `inc/`, `../common/inc` and the CMSIS include folders to the include paths, and define `STM32G474xx`. With a GCC toolchain (STM32CubeIDE), `stm32g474re.ld` can be used as the linker script.

To flash, drag the built `.bin` file onto the `NOD_G474RE` drive that appears when the NUCLEO is plugged in, or use STM32CubeProgrammer.

Debug output goes to the ST-LINK virtual COM port at 115200 8N1. `src/face.c` uses `<math.h>`, so link with `-lm` (STM32CubeIDE does this by default). Build with `-O2`: the face renderer is float-heavy and much slower at `-O0`.

Debug tags printed by the current program:

| Tag | When | Meaning |
|---|---|---|
| `[reset] cause:` | Once at boot | Why the MCU last reset. `BOR` after a power-up is normal; `BOR` again while running means the 3.3 V / 5 V supply dipped (brown-out) |
| `[servo] enable` | During staggered power-up | Each servo output switched on, 150 ms apart |
| `[gait]` | On every gait state change | `idle`, `to_stand`, `walk` with a millisecond timestamp |
| `[status]` | Every second | Link counters, stick values, gait state, and the 8 leg pulse widths in µs |
| `[face]` | Every second and on changes | LCD state, expression, frames sent, longest render and row-send time in µs |
| `[battery]` | At boot and on state changes; every 30 s while low | Battery voltage, percent, `ok` / `LOW` / `CRITICAL` / `none` (no battery, USB only). The `[status]` line also shows `bat=` |
| `[voice]` | On errors and mode changes | SEN0539 I2C read failure (at most every 2 s), hidden mode on / off |
| `[sound]` | Start, stop, end | Clip length; at the end `late` counts buffer refills that came too late (should be 0) |

## Current program: servo, gait, face and controller test

| Button | Normal mode | Calibration mode |
|---|---|---|
| A | Stand | |
| B | Sit | |
| X | Lie down | Print the current servo pulse width |
| Y | Enter calibration mode | Exit calibration mode |
| RB alone | Wave (lean back, lift the front-left leg and wave three times) | |
| Hold LB + press RB | Fire | Disabled |
| D-pad | | Up/down selects a servo, left/right adjusts ±10 µs |
| Left stick | Walk (trot): up/down = forward/back, left/right = turn. If the robot is not standing, it stands up first | Left/right adjusts the pulse width continuously |

The two TFTs are the eyes only, drawn as a 16×20 LED-style pixel grid. They follow the pose: sit = happy (^ ^ with blush, small hops), stand or walk = curious (round eyes, blinking, looking around), lie down = sleepy (closed eyes breathing, a floating z), wave = happy. Pose changes cross-fade over 650 ms.

Voice (say the wake word "Hello Robot" first): "stand up", "sit down", "lie down" and "goodbye" stand, sit, lie down and wave. The SEN0539 numbers learned commands in learning order starting from 5; fill the IDs into the `VOICE_*` macros in `src/main.c` (0 = not learned yet). There is also a hidden mode with two more learned commands: one toggles the mode, and inside it the other starts or stops an audio clip.

Audio clips are generated with `python3 tools/wav2c.py input.mp3 src/audio_song_data.c` (needs ffmpeg). Generated clip files are listed in `.gitignore` and are not committed; without one the firmware still builds and the clip has length 0.

While walking, A / B / X are ignored; release the stick to stop, then change pose. If no valid frame arrives for 200 ms, or the controller disconnects, walking stops, the legs hold their position and the launcher is disarmed.

```c
while (1) {
    RadioManager();      // ESP32 frames: parse, checksum, link timeout
    SoundManager();      // refill the audio ring buffer
    AppManager();        // map controller input to actions
    LauncherManager();   // launcher sequence
    GaitManager();       // trot gait, 20 ms tick
    ActionManager();     // keyframe actions (wave)
    VoiceManager();      // SEN0539 command ID, polled every 300 ms
    HachimiManager();    // hidden mode timeout, end of clip
    BatteryManager();    // battery voltage every 200 ms
    LowPowerManager();   // lie down and lock out motion when the battery is critical
    ServoManager();      // update all servo pulses every 20 ms
    FaceAppTask();       // eyes: render 16 rows or send one row per loop
    ReportManager();     // periodic debug output
}
```

## Planned main loop

```c
while (1) {
    RadioManager();      // controller frames from the ESP32
    SensorManager();     // distance, light, battery voltage
    TouchManager();      // MPR121
    VoiceManager();      // SEN0539
    BehaviorManager();   // the only arbiter: decides what the pet does now
    GaitManager();       // 50 Hz gait
    FaceManager();       // TFT eyes
    SoundManager();      // speaker (DAC + DMA)
    LauncherManager();   // disc launcher
    ServoManager();      // servo output
}
```

## Modules

| Layer | Module | Description | Status |
|---|---|---|---|
| System | `sys` | 170 MHz clock, SysTick 1 ms counter | Done |
| Low-level drivers | `pwm` | 50 Hz servo PWM: TIM1 PA8–PA11 and TIM3 PC6–PC9 (legs), TIM4 PB6 (coilgun servo) / PB7 (spare) | Done |
| | `usart1` | ESP32 link, PC4 TX / PC5 RX, RX interrupt + ring buffer | Done |
| | `debug` | LPUART1 PA2 / PA3, ST-LINK virtual COM port | Done |
| | `i2c1` | ~95 kHz sensor bus, PB8 SCL / PB9 SDA (PB8 is BOOT0: set nSWBOOT0 = 0), repeated-start register reads | Done |
| | `face_lcd` | Two ST7735R 128×160 TFTs on SPI2: SCK PB13, MOSI PB15, DC PB14, RST PB2, CS PB12 (left) / PB1 (right). 5.3 MHz, non-blocking init, one row per call | Done (not yet checked on the real screens) |
| | `adc1` | ADC1 single conversions, 12-bit, 640.5-cycle sampling: battery divider PA0 (IN1), coilgun sense PA1 (IN2, later) | Done |
| | `battery` | 2S Li-ion voltage on PA0 through a 100 kΩ / 47 kΩ divider, filtered, percent estimate, LOW below 6.9 V, CRITICAL below 6.5 V. After 3 s at CRITICAL the robot lies down, shows the sleepy eyes and ignores motion commands until the battery is back above 6.9 V | Done |
| | `sound` | Speaker: DAC1 PA4 → PAM8302 (SD on PB0). 8-bit 11025 Hz clips from flash, TIM6_UP drives DMA1 channel 1 into `DAC1_DHR8R1`, the main loop refills a 1 KB ring buffer (no interrupts) | Done |
| Device drivers | `sen0539` | Offline voice recognition at I2C 0x64: command ID, volume, mute, wake time | Done |
| | `lsm6dso`, `mpr121`, `us100` | Written from each datasheet | Planned |
| Application | `servo` | Angle to pulse, calibration table, limits, smooth motion, staggered power-up | Done |
| | `radio` | Frame sync, checksum, link-loss detection, stick centering and dead zone | Done |
| | `launcher` | Two-servo firing sequence with arming interlock (angles are placeholders) | Done |
| | `action` | Keyframe actions played with smooth transitions (wave) | Done |
| | `gait` | Trot gait: diagonal leg pairs half a cycle apart, 600 ms cycle, S-curve swing with knee lift, stride set by the left stick, ramped start and stop, 20 ms tick | Done (parameters to tune after assembly) |
| | `behavior` | Behavior state machine and request priority | Planned |
| | `face`, `face_app` | Three animated pixel-grid eye expressions rendered into two RGB565 frame buffers (80 KB RAM), about 12 frames/s, cross-fade between poses. Frame scheduling adapted from a teammate's face module | Done |
| | `sound` | Sound effects | Planned |
