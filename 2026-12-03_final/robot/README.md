# robot: NUCLEO-G474RE robot firmware

DogX's main firmware. It runs the gait, the two TFT eyes, voice commands, the touch and motion sensors, sound playback from an SD card and the coilgun, all from one bare-metal main loop.

## Rules

- Bare-metal, register-level C written against the STM32G4 reference manual (RM0440). No HAL, LL or CubeMX-generated code. The only ST files used are the CMSIS device header `stm32g4xx.h` (register definitions) and the startup files.
- Code comments are in Chinese. All source files use UTF-8.
- Functions use `PascalCase`. Each module exposes `XxxInit()` and `XxxManager()`. Macros are `UPPER_CASE`, variables are `snake_case`.
- Interrupt handlers only move data or set flags; all processing happens in the main loop. The one exception is the coilgun pulse timing, which runs from the 1 ms SysTick tick so the pulse length is exact.
- Module-internal variables are `static` and are accessed only through functions.
- Headers go in `inc/`, sources in `src/`.

## Build and flash

The code needs ST's `cmsis_device_g4` package (device header, `startup_stm32g474xx.s`, `system_stm32g4xx.c`) and the ARM CMSIS core headers. They can go in `reference/`, which is ignored by git:

```
git clone --depth 1 https://github.com/STMicroelectronics/cmsis_device_g4.git reference/cmsis_device_g4
git clone --depth 1 https://github.com/ARM-software/CMSIS_5.git reference/CMSIS_5
```

In STM32CubeIDE (or Keil), add the files in `src/` and the two startup files, add `inc/`, `../common/inc` and the CMSIS include folders to the include paths, and define `STM32G474xx`. With GCC, use `stm32g474re.ld` as the linker script, link with `-lm` and build with `-O2` (the eye renderer is float-heavy).

To flash, drag the `.bin` onto the `NOD_G474RE` drive, or use STM32CubeProgrammer. Debug output goes to the ST-LINK virtual COM port at 115200 8N1.

Disconnect the coilgun supply while flashing or debugging: PB4 has an internal pull-up until the firmware starts.

## Pin map

| Function | Pins | Peripheral |
|---|---|---|
| Leg servos (8) | PA8, PA9, PA10, PA11 / PC6, PC7, PC8, PC9 | TIM1 / TIM3 PWM, 50 Hz, 1 µs resolution |
| Spare servo outputs | PB6, PB7 | TIM4 PWM |
| ESP32 bridge | PC5 RX (PC4 TX optional) | USART1, 115200, RX interrupt + ring buffer |
| Debug | PA2 / PA3 | LPUART1, ST-LINK virtual COM port |
| I2C bus: voice module SEN0539 (0x64), IMU LSM6DSO (0x6A / 0x6B) | PB8 SCL, PB9 SDA | I2C1 |
| Two 1.8" TFT eyes (ST7735R) | PB13 SCK, PB15 MOSI, PB10 DC, PB2 RST, PB12 CS left, PB1 CS right | SPI2 |
| SD card (slot on the left TFT board) | PB14 MISO, PA15 CS, shares SCK / MOSI with the TFTs | SPI2 |
| Speaker (PAM8302) | PA4 audio, PB0 shutdown | DAC1 + TIM6 + DMA1 |
| Front ultrasonic US-100 | PC10 TX, PC11 RX | USART3, 9600 |
| Chin touch sensor (HW-139 / TTP223) | PC0 | GPIO input, 30 ms debounce |
| Battery voltage (100 kΩ / 47 kΩ divider) | PA0 | ADC1 IN1 |
| Coilgun | PB5 charge enable, PB4 fire (PA1 reserved for capacitor voltage) | GPIO outputs |

The tail US-100 is connected to the ESP32; its distance arrives in the controller frame (see `remote/README.md`).

## Controls (Switch Pro controller)

| Input | Action |
|---|---|
| Left stick | Walk (trot): up/down forward/back, left/right turn |
| A / B / X | Stand / sit / lie down |
| R | Wave |
| L | Coilgun: stop all motion, sit, show the lightning warning eyes and start charging (3 s max) |
| ZL | Coilgun: fire while charging (charging is switched off first, then the coil is pulsed) |
| ZR | Show the battery level on both eyes for 3 s |
| Y | Enter / exit servo calibration mode (D-pad selects a servo and adjusts ±10 µs, left stick jogs, X prints) |
| Right stick press | Enter / exit voice learning mode (also the `L` key in the serial terminal) |

If no valid frame arrives for 200 ms or the controller disconnects, the robot stops walking, holds its pose and switches the coilgun off.

## Voice commands

The SEN0539 numbers learned commands in learning order. The IDs below match our learned set; change the `VOICE_*` macros in `src/main.c` if they are relearned.

| Mode | Wake word | Command (ID) | Result |
|---|---|---|---|
| Normal | "Hello Robot" (2) | Stand up X (5), Sit down X (6), Lie down X (7), Goodbye X (8) | Stand, sit, lie down, wave. The wake word itself is answered with a quick double bark |
| Both | | 哈基米南北绿豆 (9) | Enter / leave the hidden "Hachimi" mode |
| Hidden | 曼波在吗 (1) | 曼波起立 / 坐下 / 趴下 (11, 12, 13) | Stand, sit, lie down with their own sound clips |
| Hidden | | 曼波唱首歌 (10), 曼波来首歌 (15) | Play the song; saying it again stops it |
| Hidden | | 曼波, I love you (14) | Heart eyes and a clip |
| Hidden | | 曼波, 前进四 (16) | Walk forward at full speed for 5 s while two clips play |
| Hidden | | 曼波, expelliarmus (17) | Wand action with the right front paw |
| Hidden | | 曼波, 来跳支舞 (18, 19) | Dance to the music until it ends |

Hidden mode switches the eyes to a kaomoji style and leaves by itself after 3 minutes without a hidden-mode command. The coilgun does not respond in hidden mode. A voice learning mode (right stick press) hides the periodic serial output and prints each recognized command ID with its meaning.

## Behaviors

- **Eyes:** 16 × 20 LED-style pixel grids on the two TFTs with cross-fades between expressions: happy (sit), curious (stand / walk), sleepy (lie down), love (petted), nervous (picked up), seven kaomoji faces for hidden mode, battery level, lightning warning (coilgun charging) and red warning (charge timed out).
- **Touch:** petting the chin makes the robot wag its body with love eyes and a happy sound. While it is nervous after being picked up, petting calms it down: it stands and ignores pick-up for 5 s.
- **Pick-up (IMU):** acceleration, rotation rate and tilt detect being lifted. The legs paddle with a nervous face; on a shoulder (strong tilt) the hind legs straighten and the front paws hook. When put down it returns to standing. Disabled for 10 s after boot and in hidden mode.
- **Sound:** all clips are 8-bit 11025 Hz WAV files streamed from the `DOGX` folder of a FAT32 SD card (see `sound/README.md`). Lying down starts a snore that repeats with 3 s gaps.
- **Coilgun:** L starts charging (PB5 high) after the robot sits. ZL switches charging off, waits 5 ms, then drives PB4 high for the pulse time and back low, followed by a 300 ms cooldown. Without ZL within 3 s, charging stops and the eyes show a red warning. Charging is cancelled on link loss, critical battery or calibration mode. Timing constants are in `inc/coilgun.h`.
- **Battery:** filtered voltage and percent estimate; LOW below 6.9 V, CRITICAL below 6.5 V. After 3 s at CRITICAL the robot lies down and ignores motion commands until charged.

## Main loop

```c
while (1) {
    RadioManager();       // ESP32 frames: parse, checksum, link timeout
    SoundManager();       // refill the audio ring buffer (SD card stream)
    AppManager();         // controller input
    CoilUiManager();      // coilgun charge timeout, eye overlays
    GaitManager();        // trot gait, 20 ms tick
    ActionManager();      // keyframe actions: wave, wag, wand, dance
    VoiceManager();       // SEN0539 command ID, polled every 300 ms
    HachimiManager();     // hidden mode timeout, clip chaining, dance loop
    ImuManager();         // LSM6DSO every 50 ms
    HeldManager();        // pick-up detection and reaction
    KaoManager();         // event faces in hidden mode
    TouchManager();       // chin touch
    Us100Manager();       // front ultrasonic every 100 ms
    BatteryManager();     // battery voltage every 200 ms
    LowPowerManager();    // lie down and lock out motion at critical battery
    SnoreManager();       // snore while lying down
    ServoManager();       // update all servo pulses every 20 ms
    FaceFollow();         // eyes follow the current pose
    FaceAppTask();        // eyes: render rows or send one row per loop
    ReportManager();      // periodic debug output
    SerialKeyManager();   // serial terminal keys (voice learning mode)
}
```

## Debug output

| Tag | Meaning |
|---|---|
| `[reset]` | Reset cause at boot (`BOR` after power-up is normal; `BOR` while running means the supply dipped) |
| `[status]` | Every second: link counters, sticks, gait state, coilgun state, battery, leg pulse widths |
| `[face]` | Eye state, expression changes, render and transfer times |
| `[imu]`, `[sonar]` | Acceleration, rotation rate, touch input; front and tail distances |
| `[battery]` | Voltage, percent and state changes |
| `[voice]`, `[learn]` | Recognized commands, mode changes; command IDs in learning mode |
| `[sound]`, `[sd]` | Clip start and end, SD card mount and file errors |
| `[coil]` | Charge, fire, timeout and cancel events |
| `[held]`, `[touch]` | Pick-up state changes, petting |

## Modules

| Layer | Module | Description |
|---|---|---|
| System | `sys` | 170 MHz clock, 1 ms SysTick with a hook for precise timing |
| Low-level drivers | `pwm` | 10 servo PWM outputs on TIM1, TIM3, TIM4 |
| | `usart1` | ESP32 link, RX interrupt + ring buffer |
| | `debug` | LPUART1 output and serial key input |
| | `i2c1` | I2C1 master with repeated-start register reads |
| | `adc1` | ADC1 single conversions, 12-bit |
| | `face_lcd` | Two ST7735R TFTs on SPI2, non-blocking init, one row per call |
| | `sdcard` | SD card in SPI mode on the shared SPI2 bus |
| | `sound` | DAC1 + TIM6 + DMA1 audio from memory or a streaming reader |
| Device drivers | `sen0539` | Offline voice recognition: command ID, volume, mute, wake time |
| | `imu` | LSM6DSO accelerometer and gyroscope |
| | `us100` | US-100 ultrasonic distance in UART mode |
| | `sdaudio` | Minimal FAT32 reader and WAV parser, streams clips to `sound` |
| | `battery` | Battery voltage, percent estimate, state with hysteresis |
| | `coilgun` | Coilgun charge / fire control with non-blocking pulse timing |
| Application | `servo` | Angle to pulse, calibration table, limits, smooth motion, staggered power-up |
| | `radio` | Frame sync, checksum, link-loss detection, stick dead zone, tail distance |
| | `gait` | Trot gait with ramped start and stop |
| | `action` | Keyframe actions: wave, wag, wand, dance |
| | `face`, `face_app` | Pixel-grid eye expressions rendered into RGB565 buffers, cross-fade between poses |
