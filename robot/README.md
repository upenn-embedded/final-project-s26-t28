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

Debug output goes to the ST-LINK virtual COM port at 115200 8N1.

## Current program: servo and controller test

| Button | Normal mode | Calibration mode |
|---|---|---|
| A | Stand | |
| B | Sit | |
| X | Lie down | Print the current servo pulse width |
| Y | Enter calibration mode | Exit calibration mode |
| Hold LB + press RB | Fire one disc | Disabled |
| D-pad | | Up/down selects a servo, left/right adjusts ±10 µs |
| Left stick X | Reserved for the gait | Adjusts the pulse width continuously |

If no valid frame arrives for 200 ms, or the controller disconnects, the legs hold their position and the launcher is disarmed. See `docs/servo_and_bluetooth.pdf` for details.

```c
while (1) {
    RadioManager();      // ESP32 frames: parse, checksum, link timeout
    AppManager();        // map controller input to actions
    LauncherManager();   // launcher sequence
    ServoManager();      // update all servo pulses every 20 ms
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
    FaceManager();       // OLED expressions
    SoundManager();      // speaker (DAC)
    LauncherManager();   // disc launcher
    ServoManager();      // servo output
}
```

## Modules

| Layer | Module | Description | Status |
|---|---|---|---|
| System | `sys` | 170 MHz clock, SysTick 1 ms counter | Done |
| Low-level drivers | `pwm` | 50 Hz servo PWM: TIM1 PA8–PA11 and TIM3 PC6–PC9 (legs), TIM2 PA15 / PB10 (launcher) | Done |
| | `usart1` | ESP32 link, PC4 TX / PC5 RX, RX interrupt + ring buffer | Done |
| | `debug` | LPUART1 PA2 / PA3, ST-LINK virtual COM port | Done |
| | `i2c1` | 400 kHz sensor bus, PB8 SCL / PB9 SDA (PB8 is BOOT0: set nSWBOOT0 = 0) | Planned |
| | `spi2` | OLED with DMA, PB13 / PB15, CS PB12, DC PB14, RST PC3 | Planned |
| | `adc1` | Photoresistor PA0, battery voltage PA1 | Planned |
| | `dac1` | Speaker, PA4, TIM6 trigger + DMA | Planned |
| Device drivers | `lsm6dso`, `mpr121`, `sen0539`, `vl53l4cd`, `ssd1306` | Written from each datasheet | Planned |
| Application | `servo` | Angle to pulse, calibration table, limits, smooth motion, staggered power-up | Done |
| | `radio` | Frame sync, checksum, link-loss detection, stick centering and dead zone | Done |
| | `launcher` | Two-servo firing sequence with arming interlock (angles are placeholders) | Done |
| | `gait` | Phase-based gait with sinusoidal interpolation, 20 ms tick | Planned |
| | `behavior` | Behavior state machine and request priority | Planned |
| | `face`, `sound` | OLED expressions, sound effects | Planned |
