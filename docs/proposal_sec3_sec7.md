### 3. System Block Diagram

![System Block Diagram](block_diagram.png)

**Overview.** The system has two microcontrollers. The robot is an 8-DoF quadruped (hip + knee servo on each leg) controlled by an STM32F401RE on a NUCLEO-F401RE board, mounted on a perfboard carrier in the robot body. It runs the gait engine (leg inverse kinematics at 50 Hz on the Cortex-M4 FPU) and a pet-behavior state machine that reacts to voice commands, touch, IMU events, obstacles, ambient light and remote input, and expresses itself through motion, an OLED face and sound. For play, a toy launcher on its back flicks light 3D-printed discs for the user to fetch. A handheld remote built on an STM32F103C8T6 reads an analog joystick and buttons and talks to the robot over a 915 MHz RFM69 packet-radio link using our own command/telemetry protocol. All firmware on both MCUs is bare-metal, register-level C. Solid blocks are the MVP; dashed blocks (AI camera, IR beacon navigation, water pump) are stretch goals that use spare pins without changing the core design.

**Critical components and how they communicate**

| Block | Part | Interface | Role |
|---|---|---|---|
| Leg actuators | 8 × SG92R micro servo | TIM3 + TIM4, 8 × 50 Hz hardware PWM | Walking, turning, sitting, waving, posture |
| Posture / tap sensing | LSM6DSO IMU | I2C1 + INT1 (EXTI) | Pitch/roll for terrain-adaptive stance; built-in tap detection flags a "pat" |
| Touch | MPR121 + copper pads | I2C1 + IRQ (EXTI) | Long or moving contact = "stroke", short contact = "touch" |
| Voice | DFRobot SEN0539 | I2C1 | Offline wake word + command recognition, returns a command ID; on-board speaker for replies |
| Obstacle | VL53L4CD time-of-flight sensor | I2C1 + data-ready interrupt (EXTI) | Front distance 1 to 1300 mm for obstacle avoidance |
| Ambient light | CdS photoresistor in a voltage divider | ADC1 (analog) | Dark room = pet goes to sleep, light = wakes up |
| Face | 0.96" SSD1306 OLED | SPI1 + DMA | Animated expressions; a full 1 KB frame takes ~1 ms, so animation never blocks the gait loop |
| Sound | Piezo buzzer | TIM9 PWM | Chirps, alerts, drink-water reminder |
| Toy disc launcher | SG92R trigger servo + compression spring | TIM2 PWM | Servo cocks and releases a spring that flicks the bottom disc out of a 5-disc magazine; fires only after the remote arms it and the ToF sensor sees nothing within 30 cm |
| Robot radio | RFM69HCW 915 MHz | SPI2 + DIO0 interrupt (EXTI) | Receives remote commands, sends battery / mode telemetry |
| Scheduler | (internal) | SysTick | 1 ms system tick; drives the 50 Hz gait update |
| Debug | ST-LINK virtual COM | USART2 | printf logging |
| Battery monitor | 100 k / 100 k divider | ADC1 | Low-battery warning on the OLED and auto-sit |
| Remote MCU | STM32F103C8T6 | ADC1 (joystick X/Y), EXTI (buttons), SPI1 (RFM69HCW) | Handheld controller: walk direction, speed, mode and trick buttons |
| *Stretch:* vision | DFRobot HuskyLens | USART1 | On-module face / object recognition: greet a person, spot "trash" |
| *Stretch:* beacon | 3 × TSOP38238 | GPIO (polled) | Bearing to a 38 kHz IR beacon for go-to-point delivery |
| *Stretch:* sprayer | 5 V pump + IRLB3813 MOSFET | GPIO | Water-spray action |
| *Stretch:* power monitor | INA219 | I2C1 | Measures servo-rail current for power validation and stall detection |

All robot I2C devices share one 3.3 V bus at 400 kHz. The voice module is powered at 3.3 V because the IMU is not 5 V tolerant. The I2C addresses do not overlap.

**Power regulation**

To comply with the course's EHRS battery rule, the robot does not use raw Li-ion or LiPo cells.

- **Robot source:** 4 × AA NiMH pack (4.8 V nominal, 4.0 to 5.6 V, ~1.9 Ah), through a main switch and a 7.5 A slow-blow fuse.
- **Servo rail:** the servos run directly from the pack, since 4 × NiMH matches their 4.8 V rating. Two 1000 µF bulk capacitors at the servo headers absorb inrush current.
- **5 V logic rail:** the pack voltage crosses 5 V as it discharges, so a Pololu S9V11F5 buck-boost (1.5 A) generates a stable 5 V for the Nucleo (E5V input).
- **3.3 V rail:** an MPM3610 buck module (Adafruit 4683, 1.2 A, from the lab inventory) steps the 5 V rail down to 3.3 V for the sensors and the radio.
- **Monitoring and grounding:** battery voltage is read on ADC1 so the robot can warn and sit down before the servos brown out. All grounds meet at one star point near the battery.
- **Remote:** runs from its own 3 × AA pack into the Blue Pill's 5 V pin.

Estimated budget (details in the BOM workbook's "Power Budget" tab): servos ~2.0 A typical while walking; 5 V rail ~0.4 A typical, ~1.1 A peak against a 1.5 A limit; 3.3 V rail ~0.5 A peak against a 1.2 A limit; battery ~2.5 A typical, giving roughly 35 minutes of runtime per charge. The theoretical servo peak (all 8 near stall) is ~5.6 A, so the gait keeps at most 4 legs loaded at once and firmware staggers servo start times. Servo currents are estimates and will be measured at the first sprint.

---

### 7. Bill of Materials (BOM)

We checked every part against the ESE5190 F26 Final Project Peripherals Inventory first and swapped in inventory parts wherever they fit. Component choices follow from the SRS/HRS and the course requirements:

- **Robot MCU: STM32F401RE (NUCLEO-F401RE, already owned).** We need 8 independent hardware PWM channels, two SPI buses, an I2C bus, an ADC, DMA and floating-point math for leg kinematics, with spare pins for stretch features. The on-board ST-LINK flashes and debugs both MCUs. It has the same board layout and pinout as the lab's NUCLEO-F411RE, which we can switch to if the F401RE is not approved.
- **Remote MCU: STM32F103C8T6 board (already owned).** It handles the joystick ADC, buttons and the second radio. Splitting the system into two MCUs keeps the robot firmware free of user-interface code, and lets us design and test the radio protocol between two boards we control.
- **Actuators: 10 × SG92R micro servos (8 legs + 1 launcher trigger + 1 spare).** Small enough for a desktop pet with 2.5 kg·cm of torque, and rated for 4.8 V, so they run straight from the NiMH pack without a servo regulator.
- **Toy disc launcher: one SG92R, a small compression spring and 3D-printed housing, magazine and discs.** The spring stores the launch energy and the servo only cocks and releases it, so a micro servo is enough. The spring is chosen for a short, low-energy launch (~1 m) with light PLA discs.
- **Sensing (from inventory): LSM6DSO IMU (reused from Lab 3), MPR121 touch controller, VL53L4CD time-of-flight sensor, photoresistor.** The IMU's hardware tap engine detects a "pat" and its tilt data drives terrain-adaptive posture. The MPR121 turns copper tape under the shell into 12 touch zones. The VL53L4CD replaces the ultrasonic sensor from our first draft: it is more accurate, shares the I2C bus, and needs no 5 V echo line. The photoresistor is the robot's analog sensor and drives sleep / wake behavior.
- **Interaction: DFRobot SEN0539 voice module, SSD1306 OLED (from inventory), piezo buzzer.** The voice module recognizes speech fully offline and returns a command ID over I2C, so speech processing stays off the STM32 and there is no Wi-Fi dependence during the demo. The OLED gives the pet a readable face; the buzzer adds sound effects.
- **Wireless + remote: 2 × RFM69HCW radios, an analog thumb joystick and inventory push buttons.** The joystick is a second analog input. The radios give us a real wireless link with a protocol we write ourselves, without relying on a phone.
- **Power: 4 × AA NiMH pack, Pololu S9V11F5 buck-boost, MPM3610 3.3 V buck (from inventory), bulk capacitors, switch and fuse.** These follow from the battery rule and the separate servo / logic rails described in Section 3. The inventory's 5 V buck needs at least 6 V input, so it cannot run from 4 × AA; that is why the 5 V rail still uses the Pololu buck-boost.
- **Stretch: HuskyLens AI camera, IR receivers + beacon, water pump (with inventory MOSFET and diode), INA219 current monitor (from inventory).** The HuskyLens runs face and object recognition on its own processor, which makes "recognize a person and say hi" feasible without running YOLO on a microcontroller. It is over the base budget and would need approval.

**Cost:** all MVP parts total about $214 at list price, but about $55 of that comes free from the Peripherals Inventory and the MCU boards are already owned. **About $143 needs to be ordered, leaving ~$7 of the ~$150 team budget.** If Detkin has loose servos in stock, the order drops by up to ~$60. Stretch parts add about $9 without the HuskyLens, or about $64 with it. Prices are approximate and will be re-verified before ordering. One part (Pololu S9V11F5) is not from an approved vendor and needs approval or a Detkin-stocked equivalent.

Full BOM: [Final Project BOM sheet](LINK_TO_COURSE_BOM_SHEET)

---

## 附 1：课程要求对照（写 Abstract 和答辩时可用）

| 课程要求 | 本项目如何满足 |
|---|---|
| 至少 3 个 topic | 定时器（舵机 PWM、步态调度定时、蜂鸣器 PWM）；中断（IMU 敲击、触摸、测距数据就绪、射频收包、按键）；进阶：无线通信 + 双 MCU 自定义协议、腿部逆运动学。可选再加 RTOS |
| 至少 2 个输出设备 | 舵机、OLED、蜂鸣器、玩具发射器 |
| 至少 2 个输入设备 | IMU、触摸、语音、ToF 测距、光敏电阻、遥控器摇杆 |
| 至少 1 个模拟传感器（ADC） | 机器人上的光敏电阻；遥控器上的双轴摇杆 |
| 至少 1 个 I2C 或 SPI 外设 | I2C：IMU、MPR121、语音模块、VL53L4CD；SPI：OLED、RFM69 |
| 复杂度高于 Lab 3 | 双 MCU、8 路舵机步态、多传感器行为状态机 |
| 裸机寄存器级 C | 两块 MCU 都不用 HAL / CubeMX / Arduino；所有外设驱动都自己按数据手册写 |
| 电池规定 | 不用 18650 / 锂电池，机器人用 4 节 AA 镍氢，遥控器用 3 节 AA |
| 预算约 $150 | 需下单约 $143，剩约 $7 |

## 附 2：从实验室库存直接领取的器件

| 器件 | 库存表里的型号 | 用途 |
|---|---|---|
| MPR121 触摸板 | Adafruit 1982（表里写成 2717） | 抚摸检测 |
| VL53L4CD 激光测距 | Adafruit 5396 | 避障，替换了 HC-SR04 |
| 光敏电阻 | Adafruit 161 | 机器人端模拟传感器，天黑睡觉 |
| OLED 128×64 | Adafruit 326 | 表情显示 |
| 按键（10 个装） | Adafruit 1119 | 遥控器按键 |
| 3.3 V 降压模块 | Adafruit 4683（MPM3610） | 3.3 V 电源，替换了 AZ1117 |
| LSM6DSOX IMU | Adafruit 4438 | Lab 3 的 IMU 坏了时的备用 |
| IRLB3813 MOSFET + 1N5817 二极管 | IRLB3813PBF、1N5817RLG | 进阶：水泵驱动 |
| INA219 电流传感器 | Adafruit 904 | 进阶：测舵机电流，验证功耗 |

## 附 3：需要尽快和 Account Manager 确认的事

1. **主控审批。** NUCLEO-F401RE 和 F103 都不是手册里直接列出的型号，需要助教批准。F401RE 不批准的话换实验室的 F411RE，设计不用改。
2. **Pololu 升降压模块。** 不在批准的供应商名单里，需要特批，或者问 Detkin 有没有同类模块。
3. **库存表以外的实验室物品。** 舵机、蜂鸣器、镍氢电池和充电器、电阻电容、洞洞板不在库存表里，要问 Detkin 有没有，没有的话下单大约多 $17（不含舵机）。

---

## 中文对照（组内参考）

### 3. 系统框图

**概述：** 系统用两块单片机。机器人是 8 自由度四足（每条腿髋关节 + 膝关节各一个舵机），主控是 NUCLEO-F401RE（STM32F401RE），装在机身的洞洞板载板上，负责步态（用 FPU 每秒 50 次算腿部逆运动学）和宠物行为状态机：根据语音、触摸、IMU 事件、障碍物、环境光和遥控器指令做出反应，通过动作、OLED 表情和声音表达。背上的玩具发射器可以弹出 3D 打印的小塑料片，陪人玩“捡飞盘”。手持遥控器用 F103C8T6 最小系统板，读取模拟摇杆和按键，通过 915 MHz 的 RFM69 射频模块和机器人通信，协议自己设计。两块单片机的固件都是裸机寄存器级 C。实线为 MVP，虚线为进阶目标。

**通信方式要点：**
- 8 路舵机：TIM3 + TIM4 硬件 PWM（50 Hz）；发射器舵机用 TIM2；SysTick 做 1 ms 系统节拍和 50 Hz 步态调度
- IMU、触摸芯片、语音模块、ToF 测距共用 I2C1（3.3 V，400 kHz），地址不冲突
- 光敏电阻和电池分压接 ADC1
- OLED：SPI1 + DMA；机器人端射频：SPI2 + 收包中断
- 蜂鸣器：TIM9 PWM；调试串口：USART2；摄像头（进阶）：USART1
- 遥控器：摇杆两路接 F103 的 ADC，按键走 EXTI，射频走 SPI1

**电源（遵守课程电池规定，不用锂电池）：**
- 机器人用 4 节 AA 镍氢（4.8 V），经开关和 7.5 A 慢熔保险丝
- 舵机直接接电池，舵机排针处放两个 1000 µF 电容
- 逻辑 5 V 用升降压模块（Pololu S9V11F5）；3.3 V 用库存里的 MPM3610 降压模块，从 5 V 降下来
- ADC 监测电池电压，电量低时报警并让机器人趴下；所有地线单点汇合
- 遥控器用 3 节 AA 单独供电

**功耗估算：** 舵机典型约 2 A，电池典型约 2.5 A，一次充电约 35 分钟。

### 7. BOM

先逐项对照了实验室库存表，能用库存的都换成了库存件：
- **NUCLEO-F401RE、F103 最小系统板：** 已有
- **SG92R 舵机 ×10（腿 8 个 + 发射器 1 个 + 备用 1 个）：** 需下单
- **玩具发射器：** 舵机拉紧并释放小弹簧，把弹匣最下面的塑料片弹出去；外壳、弹匣、塑料片都 3D 打印，弹簧从 Amazon 买（非电子类）
- **库存件：** MPR121、VL53L4CD（替换 HC-SR04，更准、走 I2C）、光敏电阻（机器人端模拟传感器）、OLED、按键、3.3 V 降压模块；IMU 复用 Lab 3
- **需下单：** SEN0539 语音模块、两个 RFM69HCW、摇杆、Pololu 升降压模块、电池盒、开关保险丝、电容、铜箔、螺丝
- **进阶：** HuskyLens、红外信标、水泵（MOSFET 和二极管用库存）、INA219 电流监测（库存）

**费用：** MVP 原价合计约 $214，其中约 $55 由库存提供，主控板已有。**需下单约 $143，预算只剩约 $7。** 实验室如果有舵机，最多能省约 $60。 进阶部分不含 HuskyLens 约 $9，含 HuskyLens 约 $64。
