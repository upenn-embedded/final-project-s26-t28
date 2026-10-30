# Quadruped Cyber-Pet

ESE 5190 Smart Devices, Fall 2026, Final Project

**Team name / number:** DogX / Team 28

| Name | GitHub | Proposal sections |
|---|---|---|
| Zhenyu Liu | [Yuchen-10001](https://github.com/Yuchen-10001) | 3. System Block Diagram, 7. BOM, 8. Final Demo |
| Tiebing Tang | [SimonTang02](https://github.com/SimonTang02) | 5. SRS, 6. HRS |
| Jincheng Xie | xiejincheng2004-spec | 1. Abstract, 2. Motivation, 4. Design Sketches ,9. Sprint Planning |

**Repository:** https://github.com/upenn-embedded/final-project-s26-t28

---

## Final Project Proposal

### 1. Abstract

DogX is a four-legged robotic companion for indoor study breaks.
It combines walking, touch and voice interaction, OLED expressions,
and a five-disc launcher. An Xbox controller connects through an
ESP32 Bluetooth receiver, while an STM32G474RE manages motion,
sensors, and behavior.

### 2. Motivation

We want to make study breaks more playful through a robot that
users can guide, pet, and play with. The project gives us experience
integrating embedded control, wireless communication, sensing,
and mechanical design.

### 3. System Block Diagram

*Owner: Zhenyu Liu*

![System Block Diagram](docs/block_diagram.png)

The robot is an 8-DoF quadruped (two joints per leg) controlled by an STM32G474RE on a NUCLEO-G474RE board, whose 12-bit DAC also plays music and sounds through a small amplifier and speaker. The diagram groups the blocks by function: locomotion, awareness, pet interaction, disc launcher and remote control. An Xbox Wireless Controller drives the robot over Bluetooth: an ESP32-WROOM-32 board pairs with the controller and forwards stick and button data to the NUCLEO over UART. All robot firmware is bare-metal, register-level C. Dashed blocks are optional.

**Critical components and interfaces**

| Function | Part | Interface | Role |
|---|---|---|---|
| Locomotion | LSM6DSO IMU | I2C1 + interrupt | Body posture, pat detection |
| Locomotion | 8 × SG92R servo | PWM (TIM1, TIM3) | Legs |
| Awareness | Photoresistor | ADC1 (analog) | Sleep / wake |
| Awareness | VL53L4CD distance sensor | I2C1 + interrupt | Obstacle detection |
| Pet interaction | MPR121 touch controller | I2C1 + interrupt | Stroke detection |
| Pet interaction | SEN0539 voice module | I2C1 | Offline voice commands |
| Pet interaction | SSD1306 OLED | SPI2 + DMA | Facial expressions |
| Pet interaction | PAM8302 amplifier + speaker | DAC1 + DMA | Music, barks, alerts |
| Disc launcher | 2 × SG92R servo + spring | PWM (TIM2) | Feeds and fires one disc |
| Remote control | ESP32-WROOM-32 | USART1 | Bluetooth bridge to the Xbox controller |
| Power | Battery divider | ADC1 | Low-battery cutoff |
| *Optional* | HuskyLens camera | USART3 | Recognize people |
| *Optional* | 3 × IR receiver | GPIO + EXTI | Find the beacon |

**Power**

- 2S Li-ion pack (7.2 V nominal, 3.25 Ah) with a built-in protection circuit (PCM), through a switch and a 5 A blade fuse. As approved by the teaching team, all team members will complete the EHRS battery safety training before using it. The pack is charged off the robot with an 8.4 V 2S charger.
- Three regulators run from the battery: a 5 V 3 A UBEC for the ten servos (with 1000 µF bulk capacitors), a 5 V MPM3610 for the NUCLEO (E5V), ESP32 and audio amplifier, and a 3.3 V MPM3610 for the sensors and OLED. The servos have their own regulator so their current spikes stay off the logic supply.
- A 100k / 47k divider feeds the battery voltage to ADC1. Firmware warns at 7.0 V and sits the robot down at 6.6 V (3.3 V per cell); the PCM is the hardware backstop. All grounds meet at one point. Estimated runtime is about 75 minutes (power budget in `docs/BOM.xlsx`).

---

### 4. Design Sketches

*Owner: Jincheng Xie*

#### 4.1 Overall Appearance

The robot has four corner-mounted legs with two joints per leg.
An OLED face and distance sensor sit at the front, while the
upper deck carries two touch zones and a disc launcher.

![Overall appearance](<4.outlook/01 overallappearance.png>)

#### 4.2 Internal Layout

The two-deck chassis separates the launcher from the electronics.
The battery sits low and near the center. The frame uses
3D-printed parts, screws, and standoffs, with a removable top
deck for access.

![Internal layout](4.outlook/02-internal-layout.png)

#### 4.3 Disc Launcher

A vertical feeder holds five discs. A servo cocks and releases
a spring-driven pusher to launch the bottom disc, then repeats
the cycle for the next disc.

![Disc launcher](4.outlook/03-launcher-concept.png)

#### 4.4 Xbox Controller and ESP32

An Xbox controller sends stick and button inputs over Bluetooth
to an ESP32 on the robot. The ESP32 forwards commands to the
STM32G474RE over UART. The left stick controls movement, while
buttons select modes and actions. LB arms the launcher, and a
new RB press fires it. Losing the connection stops movement
and disarms the launcher.

![Xbox controller and ESP32](4.outlook/xbox-esp32-controller.svg)

### 5. Software Requirements Specification (SRS)

*Owner: Tiebing Tang*

Core MVP functions and proposed tests; all validation is pending.

| ID | Software requirement | Proposed test |
|---|---|---|
| **SRS-01** | The robot shall walk forward and backward, turn, perform basic poses, and adjust its posture using filtered IMU readings. | Demonstrate basic movements and compare raw and filtered IMU readings during gentle tilting. |
| **SRS-02** | The robot shall follow Xbox controller inputs through the ESP32 bridge and stop movement and disarm the launcher when controller data is lost. | Operate the controller, then interrupt Bluetooth or UART and check stopping and reconnection. |
| **SRS-03** | The robot shall warn with an expression and sound when it detects an obstacle, without stopping, and shall sit down and disable walking and launching on low battery. | Place an obstacle and lower the bench-supply voltage to check both responses. |
| **SRS-04** | Voice and controller commands shall trigger sit, stand, and wave; strokes and taps shall produce different expressions and sounds. | Try voice commands, controller buttons, strokes, and taps and observe the responses. |
| **SRS-05** | The robot shall lie down in darkness and stand awake when light returns, with matching expressions and no automatic walking. | Cover and uncover the light sensor and observe posture and expression changes. |
| **SRS-06** | The robot shall launch one disc per armed controller request only while stationary. | Test normal firing and requests made while unarmed or moving. |

### 6. Hardware Requirements Specification (HRS)

*Owner: Tiebing Tang*

Hardware capabilities needed for the same core functions.

| ID | Hardware requirement | Proposed test |
|---|---|---|
| **HRS-01** | The robot shall use independent hardware PWM to drive four two-joint legs and a servo-operated five-disc launcher. | Check servo signals and demonstrate standing, walking, and single-disc feeding with all hardware installed. |
| **HRS-02** | The robot shall read ambient light and battery voltage through its ADC. | Change illumination and supply voltage and observe the corresponding ADC readings. |
| **HRS-03** | I2C sensors shall provide posture, touch, voice-command, and front-distance inputs. | Tilt, touch, speak to, and approach the robot while checking sensor readings. |
| **HRS-04** | The robot shall provide an OLED face and a speaker for expressions, music, notifications, and warnings. | Trigger representative pet states and check the displayed expressions and sounds. |
| **HRS-05** | An ESP32 shall pair with the Xbox controller over Bluetooth and forward its inputs to the NUCLEO over UART. | Pair the controller and check that stick and button actions reach the robot. |
| **HRS-06** | A protected 2S Li-ion pack shall power the servos through a 5 V servo regulator and feed separate regulated supplies for the NUCLEO, ESP32, sensors, and display. | Operate the modules together and measure the power rails while checking for resets. |

[Validation tracker](docs/requirements_validation.csv)

### 7. Bill of Materials (BOM)

*Owner: Zhenyu Liu*

We checked every part against the course Peripherals Inventory first and use inventory parts where they fit.

| Component | Part | Qty | Function | Source |
|---|---|---|---|---|
| Robot MCU | NUCLEO-G474RE | 1 | Runs all robot firmware; DAC for audio | Owned |
| Bluetooth bridge | ESP32-WROOM-32 dev board | 1 | Xbox controller to UART | Owned |
| Game controller | Xbox Wireless Controller | 1 | Handheld control | Owned |
| Servos | SG92R | 10 | 8 leg joints, 2 launcher | Order |
| IMU | LSM6DSO | 1 | Posture, pat detection | Owned (Lab 3) |
| Touch | MPR121 + 3 rolls of copper tape | 1 | Touch pads at several body locations | Lab + order tape |
| Voice | DFRobot SEN0539 | 1 | Offline voice commands | Order |
| Distance | VL53L4CD | 1 | Obstacle detection | Lab |
| Light sensor | Photoresistor | 1 | Sleep / wake (analog input) | Lab |
| Display | SSD1306 OLED | 1 | Facial expressions | Lab |
| Audio | PAM8302 amplifier + 3 W speaker | 1 set | Music, barks, alerts | Order |
| Launcher | Springs + 3D-printed parts | 1 set | Disc launcher | Order / print |
| Battery | 2S Li-ion pack with PCM (7.2 V, 3.25 Ah) + 8.4 V 2S charger | 1 | Robot battery | Order |
| Power | 5 V UBEC (servos), 5 V and 3.3 V MPM3610 regulators, switch, fuse, capacitors | 1 set | Regulated rails | Lab / order |
| Optional | HuskyLens, IR receivers + beacon, INA219 | | Camera, beacon, current monitor | Order / lab |

**Cost:** the [DigiKey cart](https://www.digikey.com/short/3nmv9vmt) is $155.89, plus about $8 of compression springs from Amazon, about $164 in total before shipping and tariff. This is slightly over the ~$150 team budget, which the teaching team allows. The regulators, MPR121, VL53L4CD, OLED and photoresistor come from the course inventory. Using the ESP32 as a Bluetooth bridge needs teaching-team approval.

Full BOM: [ESE5190 F26 Final Project BOM, Team 28 DogX](https://docs.google.com/spreadsheets/d/1VCQRuTi0vgCBoJf31gi9lNMFTNGTjS-b_5yvWO85uvw/edit?gid=2071228825#gid=2071228825). Working copy with power budget: [docs/BOM.xlsx](docs/BOM.xlsx)

### 8. Final Demo

*Owner: Zhenyu Liu*

The demo runs on a tabletop or floor area of about 1.5 m × 1 m. No outdoor space or wearable setup is needed.

**Demo sequence**

1. **Wake up:** uncover the light sensor; the robot stands up and shows an awake face.
2. **Drive:** walk forward, backward and turn with the Xbox controller.
3. **Obstacle:** place a box in front; the robot detects it and shows an alert face with a warning beep.
4. **Interaction:** stroke the touch pads (happy), tap the body (annoyed), and give voice commands (sit, stand, wave).
5. **Play:** park, arm the launcher (LB), and fire one disc (RB) toward a marked landing zone.
6. **Sleep:** cover the light sensor; the robot lies down with a sleeping face.

**Constraints and plans**

- **Battery:** one charged pack runs about 75 minutes, which covers the 60-minute slot. We will charge it fully before the session and bring the charger.
- **Battery safety:** the pack has a protection circuit, sits in a fire-resistant bag when not in use, is never charged unattended, and is retired if it swells.
- **Noise:** voice recognition may struggle in a crowded room. We will speak close to the robot, and every voice action can also be triggered from the controller.
- **Bluetooth:** pair the controller with the ESP32 before the session.
- **Launcher safety:** fire only toward an empty, marked landing zone. Discs are light PLA.
- **Spares:** a spare servo, and calibrated leg angles stored in firmware so a replaced servo can be re-zeroed quickly.

### 9. Sprint Planning

| Milestone | Functionality Achieved | Distribution of Work |
|---|---|---|
| Sprint #1 | Assemble the frame, verify power, and achieve a stable stance. | Zhenyu: power and sensors; Jincheng: frame and legs; Tiebing: servo control. |
| Sprint #2 | Implement walking, Xbox control, and basic interaction. | Zhenyu: interaction; Jincheng: ESP32–STM32 link; Tiebing: gait control. |
| MVP Demo | Demonstrate remote walking, turning, and touch feedback. | All: integration and testing. |
| Final Demo | Add disc launching and obstacle detection. Verify walking, command delivery, five launch cycles, and battery runtime. | Zhenyu: behavior; Jincheng: launcher; Tiebing: validation; all: final demo. |
