# Dog X — Interactive Quadruped

**ESE 5190 Smart Devices · Fall 2026 · Team 28**

Zhenyu Liu, Tiebing Tang, and Jincheng Xie

Dog X walks forward, reverses, and turns under Switch controller input. Its two LCD eyes change expression with its posture. Petting it produces a happy face and a tail wag, and lifting it triggers a struggling motion.

## Demo

<video controls playsinline preload="metadata" width="360" style="max-width: 100%; height: auto;" poster="./docs/demo/dogx-front.jpg">
  <source src="./docs/demo/dogx-demo.mp4" type="video/mp4">
</video>

[Watch the full demo (1 min 15 s)](https://upenn-embedded.github.io/final-project-s26-t28/docs/demo/dogx-demo.mp4) · [Jump to voice control (0:16–0:30)](https://upenn-embedded.github.io/final-project-s26-t28/docs/demo/dogx-demo.mp4#t=16,30). Turn on the sound to hear the stand and sit commands and Dog X's bark.

### Hardware photos

| | |
|---|---|
| ![Dog X with both LCD eyes lit and the Switch controller in front](docs/demo/dogx-front.jpg) | ![Open chassis with the circuit boards and wiring exposed](docs/demo/dogx-open-chassis.jpg) |
| **Assembled robot.** Both LCDs show the happy expression. | **Inside the chassis.** Removing the cover exposes the boards and wiring. |
| ![Side view of the hip and knee servos](docs/demo/dogx-side.jpg) | ![Opposite side of the robot with the leg linkages visible](docs/demo/dogx-opposite-side.jpg) |
| **Leg assembly.** The hip and knee servos drive the leg links. | **Opposite side.** The electronics sit between the two pairs of legs. |
| ![Rear view of the chassis, legs, and wiring](docs/demo/dogx-rear.jpg) | ![Soldered prototyping board with headers and two capacitors](docs/demo/dogx-prototype-board.jpg) |
| **Rear view.** Wiring runs from the chassis to the leg joints. | **Prototyping board.** Headers, plug-in modules, and capacitors are visible before installation. |

## System and firmware

![Switch controller to ESP32 over Bluetooth, then UART to STM32 controlling eight leg servos and two LCDs. Sensor interfaces and power paths are shown below.](docs/dogx-system.png)

**Two places to open during the demo**

1. **Receive a command.** The USART1 interrupt buffers incoming bytes. `RadioManager()` passes them to `ParseByte()` to reconstruct the controller frame. [Open the receive loop](https://github.com/upenn-embedded/final-project-s26-t28/blob/6fe2fd8ae92c8ab0178cecf1ac59cf7c016fec58/robot/src/radio.c#L151-L165).
2. **Update posture and expression.** In `NormalManager()`, the sit command calls `ServoMovePose(pose_sit, …)` for the legs and `SetFace(FACE_HAPPY_SIT)` for the eyes. [Open the sit handler](https://github.com/upenn-embedded/final-project-s26-t28/blob/6fe2fd8ae92c8ab0178cecf1ac59cf7c016fec58/robot/src/main.c#L220-L224).

## Exploded view

![Exploded view of Dog X with labeled frame, mounts, electronics, and legs](docs/dogx-exploded-view.jpg)

## Hardware requirements (HRS)

| ID | Requirement | Verification and evidence |
|---|---|---|
| HRS-01 | **Leg joints.** Each of the four legs shall have one hip servo and one knee servo. | The assembled robot has four hips and four knees. Identify all eight joints on the robot. |
| HRS-02 | **Battery sensing.** A voltage divider shall feed a scaled battery voltage to PA0 / ADC1. | Divider wiring is confirmed. Meter voltage and the ADC-derived battery voltage have yet to be recorded. |
| HRS-03 | **Sensor interfaces.** The STM32 shall read touch over GPIO, the IMU over I²C, and range over UART. | The December 1 firmware contains all three drivers. Petting, lifting, and obstacle detection produced responses on the robot. |
| HRS-04 | **Independent LCDs.** The two eye LCDs shall share SPI2 and have separate chip selects. | Both eyes display expressions. Separate chip selects are present in the driver. A one-eye-at-a-time refresh test is pending. |
| HRS-05 | **Wireless control link.** The ESP32 shall relay Switch controller input to the STM32 over UART. | With the controller paired, the team commanded forward and reverse. Dog X moved in both directions. |
| HRS-06 | **Power supply.** A buck converter shall supply a nominal 5 V to the leg servos and LCDs from the 7.2 V nominal battery. | Legs and eyes operated on battery power. Rail voltages at rest and during walking are pending. |

## Software requirements (SRS)

| ID | Requirement | Verification and evidence |
|---|---|---|
| SRS-01 | **Directional movement.** Dog X shall walk forward, reverse, and turn in response to directional input. | All three movements were observed. Show the joystick and the robot in the same frame. |
| SRS-02 | **Pose and expression.** A pose command shall select the matching leg posture and eye expression. | Changing buttons changed both outputs on the robot. For the sit command, the firmware selects the seated pose and happy eyes in the same branch. |
| SRS-03 | **Obstacle detection.** The firmware shall detect a forward obstacle from the ultrasonic range reading. | Detection was observed. To quantify range accuracy, compare the reported millimeters with two known distances. |
| SRS-04 | **Petting response.** A touch shall trigger happy eyes and a tail wag. | The team observed both responses to a touch. Frame the eyes and tail together. |
| SRS-07 | **Pickup response.** Lifting Dog X from rest shall trigger its struggling motion. | Lifting the robot triggered the motion. Demonstrate this with the controller untouched. |
| SRS-08 | **Acoustic wake-up.** Dog X shall wake on a supported voice cue or an imitated bark. | The team reports both wake-up methods work. Demonstrate each from the same pre-wake state. |

The final build added pickup and acoustic wake-up (SRS-07/08) and retired light-triggered sleep/wake (SRS-05). The photoresistor was omitted. [Original proposal and IDs](https://github.com/upenn-embedded/final-project-s26-t28/blob/6fe2fd8ae92c8ab0178cecf1ac59cf7c016fec58/README.md).

**Validation evidence.** The [demo and hardware photos](#demo) show both eye displays operating, the leg assemblies, and the robot responding to voice commands. The final report requires quantified results and evidence for at least three HRS and three SRS. Battery-voltage measurements and the one-eye-at-a-time refresh test are still pending.

## Seven course requirements

1. **Technical topics · at least three.** UART receive interrupts buffer controller bytes. Joystick calibration and a dead zone condition the input. Two eye buffers occupy 80 KiB and render in 16-row bands. The Bluetooth bridge also demonstrates wireless communication. **Live check.** Release the stick, change the face, and open the receive, dead-zone, and rendering code. [UART interrupt](https://github.com/upenn-embedded/final-project-s26-t28/blob/6fe2fd8ae92c8ab0178cecf1ac59cf7c016fec58/robot/src/usart1.c) · [Joystick processing](https://github.com/upenn-embedded/final-project-s26-t28/blob/6fe2fd8ae92c8ab0178cecf1ac59cf7c016fec58/robot/src/radio.c) · [Eye buffers](https://github.com/upenn-embedded/final-project-s26-t28/blob/6fe2fd8ae92c8ab0178cecf1ac59cf7c016fec58/robot/src/face_app.c). The firmware also includes low-battery motion protection and a DAC audio driver. Live voltage-triggered protection and DAC playback remain unverified. [Low-battery handling](https://github.com/upenn-embedded/final-project-s26-t28/blob/6fe2fd8ae92c8ab0178cecf1ac59cf7c016fec58/robot/src/main.c#L527-L568) · [DAC driver](https://github.com/upenn-embedded/final-project-s26-t28/blob/6fe2fd8ae92c8ab0178cecf1ac59cf7c016fec58/robot/src/sound.c).

2. **Output devices · at least two.** Eight leg servos drive locomotion and two LCDs display expressions. The robot also has a speaker and wags its tail. **Live check.** Command sit to show the legs and eyes together. Pet the robot to show the tail.

3. **Input devices · at least two.** The robot accepts Switch controller input, touch, IMU motion, ultrasonic range, and acoustic wake cues. **Live check.** Pet, lift, and place an obstacle in front of the robot. Try a voice cue or imitated bark.

4. **Analog sensor and MCU ADC.** The battery divider is wired to PA0 / ADC1. The firmware averages eight ADC samples and filters the voltage. The final serial reading and course acceptance of battery sensing are pending. **Live check.** Compare the meter voltage with the ADC-derived battery voltage in the serial log. [ADC sampling and filter](https://github.com/upenn-embedded/final-project-s26-t28/blob/6fe2fd8ae92c8ab0178cecf1ac59cf7c016fec58/robot/src/battery.c).

5. **Serial peripherals · I²C or SPI.** The STM32 reads the IMU and voice module on I²C and drives both eye LCDs over SPI2 using separate chip selects. **Live check.** Change the eye expression and show the LCD driver, or display a changing IMU reading. [LCD driver](https://github.com/upenn-embedded/final-project-s26-t28/blob/6fe2fd8ae92c8ab0178cecf1ac59cf7c016fec58/robot/src/face_lcd.c).

6. **Complexity beyond Lab 3.** Eight joints, asynchronous controller input, dual-screen rendering, and several sensors share one application loop. **Live check.** Switch from walking to sitting and trace one command to both joint targets and the eyes.

7. **System integration.** One battery-powered build combines the wireless bridge, controller firmware, electronics, and four-leg mechanism. **Live check.** On one boot, walk, turn, sit, pet, and lift the robot.
