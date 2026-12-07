# Dog X — Interactive Quadruped

**ESE 5190 Smart Devices · Fall 2026 · Team 28**

Zhenyu Liu, Tiebing Tang, and Jincheng Xie

![Dog X on the lab bench beside its Switch controller, with both LCD eyes lit and the front ultrasonic sensor visible.](docs/demo/dogx-overview.jpg)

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
| HRS-01 | **Leg joints.** Each of the four legs shall have one hip servo and one knee servo. | The [side view](docs/demo/dogx-side.jpg) and [opposite side view](docs/demo/dogx-opposite-side.jpg) show the hip and knee assemblies. [0:45–0:47.5][clip-walk] shows them moving under load as Dog X walks forward. |
| HRS-02 | **Battery sensing.** A voltage divider shall feed a scaled battery voltage to PA0 / ADC1. | At [0:37][clip-battery], the left LCD shows a battery icon and the right LCD shows the estimated charge as a percentage. The display uses the [ADC-derived estimate][battery-estimate]. We did not record a simultaneous meter reading to check voltage accuracy. |
| HRS-03 | **Sensor interfaces.** The STM32 shall read touch over GPIO, the IMU over I²C, and range over UART. | The firmware contains all three drivers. [0:50–0:56][clip-pet] shows the touch response and [1:02–1:08][clip-lift] shows the pickup response. The team also observed obstacle detection. Bus-level verification still requires signal captures or sensor logs. |
| HRS-04 | **Independent LCDs.** The two eye LCDs shall share SPI2 and have separate chip selects. | **Independent display control passed.** At [0:37][clip-battery], the left LCD shows a battery icon while the right LCD shows a percentage. At [0:51.5][clip-eyes], the pink cheek marks appear on opposite sides. The firmware [mirrors the marks for each eye][eye-renderer] and [selects one LCD per SPI2 transfer][eye-select] using PB12 and PB1 as chip selects. |
| HRS-05 | **Wireless control link.** The ESP32 shall relay Switch controller input to the STM32 over UART. | **End-to-end control passed.** We used the paired Switch controller to command forward and reverse. Dog X moved in the requested direction for both commands. The [video at 0:45–0:47.5][clip-walk] shows forward motion. The [bridge documentation](remote/README.md) describes how controller inputs reach the STM32. |
| HRS-06 | **Power supply.** A buck converter shall supply a nominal 5 V to the leg servos and LCDs from the 7.2 V nominal battery. | **Battery-powered operation passed.** With the battery connected through the buck converter, the leg servos moved the robot and both LCDs displayed eyes during walking. The [video at 0:45–0:47.5][clip-walk] shows both loads operating together. The converter output has a 5 V design target. We did not record a voltage measurement under load. |

## Software requirements (SRS)

| ID | Requirement | Verification and evidence |
|---|---|---|
| SRS-01 | **Directional movement.** Dog X shall walk forward, reverse, and turn in response to directional input. | At [0:45–0:47.5][clip-walk], Dog X takes steps toward the camera. The team observed reverse and turning separately. |
| SRS-02 | **Pose and expression.** A pose command shall select the matching leg posture and eye expression. | The [0:16–0:30 voice test][clip-voice] demonstrates commanded standing and sitting. Both eye displays change expression, and Dog X barks in response. The team also observed posture and eye changes with controller buttons. |
| SRS-03 | **Obstacle detection.** The firmware shall detect a forward obstacle from the ultrasonic range reading. | At [0:10–0:14.5][clip-hand], a hand approaches the front sensor and the eyes widen. The team observed obstacle detection. Confirming the ultrasonic trigger in this recording would require a synchronized range reading. |
| SRS-04 | **Petting response.** A touch shall trigger happy eyes and a tail wag. | At [0:50–0:56][clip-pet], the demonstrator touches Dog X's head and both eyes change to smiling arcs. The team observed the tail wag in person. The tail is out of view here. |
| SRS-06 | **Electromagnetic launcher.** [Original SRS-06 specification](docs/requirements_validation.csv). | The team identified one launch in the [1:10–1:15 demo segment][clip-launch]. Full verification of SRS-06 remains pending. |
| SRS-07 | **Pickup response.** Lifting Dog X from rest shall trigger its struggling motion. | **Pickup response observed.** At [1:02][clip-lift], Dog X is lifted from rest. Its legs paddle while it is held, and it returns to the bench by 1:08. The STM32 [uses IMU acceleration, angular velocity, and tilt to enter the paddling state][pickup-detection]. |
| SRS-08 | **Acoustic wake-up.** Dog X shall wake on a supported voice cue or an imitated bark. | The team reports both wake-up methods work. [0:16–0:30][clip-voice] demonstrates spoken commands and Dog X's bark in reply. A transition from sleep after a voice cue or an imitated bark still needs a recording. |

[clip-hand]: https://upenn-embedded.github.io/final-project-s26-t28/docs/demo/dogx-demo.mp4#t=10,14.5
[clip-voice]: https://upenn-embedded.github.io/final-project-s26-t28/docs/demo/dogx-demo.mp4#t=16,30
[clip-battery]: https://upenn-embedded.github.io/final-project-s26-t28/docs/demo/dogx-demo.mp4#t=37,39
[battery-estimate]: https://github.com/upenn-embedded/final-project-s26-t28/blob/e1aef89712450f1424bc60dcbfe548a123cc92da/robot/src/battery.c#L83-L121
[clip-walk]: https://upenn-embedded.github.io/final-project-s26-t28/docs/demo/dogx-demo.mp4#t=45,47.5
[clip-pet]: https://upenn-embedded.github.io/final-project-s26-t28/docs/demo/dogx-demo.mp4#t=50,56
[clip-eyes]: https://upenn-embedded.github.io/final-project-s26-t28/docs/demo/dogx-demo.mp4#t=51.5,53
[eye-renderer]: https://github.com/upenn-embedded/final-project-s26-t28/blob/e1aef89712450f1424bc60dcbfe548a123cc92da/robot/src/face.c#L258-L266
[eye-select]: https://github.com/upenn-embedded/final-project-s26-t28/blob/e1aef89712450f1424bc60dcbfe548a123cc92da/robot/src/face_lcd.c#L94-L114
[clip-lift]: https://upenn-embedded.github.io/final-project-s26-t28/docs/demo/dogx-demo.mp4#t=62,68
[pickup-detection]: https://github.com/upenn-embedded/final-project-s26-t28/blob/e1aef89712450f1424bc60dcbfe548a123cc92da/robot/src/main.c#L1229-L1278
[clip-launch]: https://upenn-embedded.github.io/final-project-s26-t28/docs/demo/dogx-demo.mp4#t=70,75

The final build added pickup and acoustic wake-up (SRS-07/08) and retired light-triggered sleep/wake (SRS-05). The photoresistor was omitted. [Original proposal and IDs](https://github.com/upenn-embedded/final-project-s26-t28/blob/6fe2fd8ae92c8ab0178cecf1ac59cf7c016fec58/README.md).

**Validation summary.** Dog X has eight joints across four legs (HRS-01). At [0:37][clip-battery], the left screen showed a battery icon while the right showed the estimated charge, demonstrating battery status and independent LCD output (HRS-02/04). At [1:02][clip-lift], lifting the robot triggered the IMU-based leg-paddling response (HRS-03, SRS-07). The paired controller produced both requested directions of travel (HRS-05), and the battery powered the servos and both screens together (HRS-06). The ADC voltage comparison and measurement of the 5 V rail under load remain open.

## Seven course requirements

1. **Technical topics · at least three.** UART receive interrupts buffer controller bytes. Joystick calibration and a dead zone condition the input. Two eye buffers occupy 80 KiB and render in 16-row bands. The Bluetooth bridge also demonstrates wireless communication. **Live check.** Release the stick, change the face, and open the receive, dead-zone, and rendering code. [UART interrupt](https://github.com/upenn-embedded/final-project-s26-t28/blob/6fe2fd8ae92c8ab0178cecf1ac59cf7c016fec58/robot/src/usart1.c) · [Joystick processing](https://github.com/upenn-embedded/final-project-s26-t28/blob/6fe2fd8ae92c8ab0178cecf1ac59cf7c016fec58/robot/src/radio.c) · [Eye buffers](https://github.com/upenn-embedded/final-project-s26-t28/blob/6fe2fd8ae92c8ab0178cecf1ac59cf7c016fec58/robot/src/face_app.c). The firmware also includes low-battery motion protection and a DAC audio driver. Live voltage-triggered protection and DAC playback remain unverified. [Low-battery handling](https://github.com/upenn-embedded/final-project-s26-t28/blob/6fe2fd8ae92c8ab0178cecf1ac59cf7c016fec58/robot/src/main.c#L527-L568) · [DAC driver](https://github.com/upenn-embedded/final-project-s26-t28/blob/6fe2fd8ae92c8ab0178cecf1ac59cf7c016fec58/robot/src/sound.c).

2. **Output devices · at least two.** Eight leg servos drive locomotion and two LCDs display expressions. The robot also has a speaker and wags its tail. **Live check.** Command sit to show the legs and eyes together. Pet the robot to show the tail.

3. **Input devices · at least two.** The robot accepts Switch controller input, touch, IMU motion, ultrasonic range, and acoustic wake cues. **Live check.** Pet, lift, and place an obstacle in front of the robot. Try a voice cue or imitated bark.

4. **Analog sensor and MCU ADC.** The battery divider is wired to PA0 / ADC1. The firmware averages eight ADC samples and filters the voltage. The final serial reading and course acceptance of battery sensing are pending. **Live check.** Compare the meter voltage with the ADC-derived battery voltage in the serial log. [ADC sampling and filter](https://github.com/upenn-embedded/final-project-s26-t28/blob/6fe2fd8ae92c8ab0178cecf1ac59cf7c016fec58/robot/src/battery.c).

5. **Serial peripherals · I²C or SPI.** The STM32 reads the IMU and voice module on I²C and drives both eye LCDs over SPI2 using separate chip selects. **Live check.** Change the eye expression and show the LCD driver, or display a changing IMU reading. [LCD driver](https://github.com/upenn-embedded/final-project-s26-t28/blob/6fe2fd8ae92c8ab0178cecf1ac59cf7c016fec58/robot/src/face_lcd.c).

6. **Complexity beyond Lab 3.** Eight joints, asynchronous controller input, dual-screen rendering, and several sensors share one application loop. **Live check.** Switch from walking to sitting and trace one command to both joint targets and the eyes.

7. **System integration.** One battery-powered build combines the wireless bridge, controller firmware, electronics, and four-leg mechanism. **Live check.** On one boot, walk, turn, sit, pet, and lift the robot.

## Conclusion

We achieved most of our original goals for Dog X. We could drive it with a Switch controller, ask it to stand or sit by voice, and see it respond to touch and nearby obstacles. We also demonstrated the electromagnetic launcher. One interaction we were especially proud of was the pickup response. When we lifted Dog X, the STM32 used the IMU readings to detect the motion and make the legs paddle.

Extended walking revealed a limitation that short demonstrations had missed. After repeated steps, the legs began to sag and sometimes failed to return to their starting positions. In the next revision, we would strengthen the leg assemblies and test how consistently they return to the same pose over repeated walking cycles. We would also redesign the electronics layout so the exposed prototype board fits inside the chassis, and evaluate running speech recognition on an ESP32 with a microphone to reduce the number of boards and wires.
