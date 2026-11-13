# Quadruped v0 — Mechanical Layout and Assembly

Quadruped v0 is a compact, spider-style robot built around eight SG92R servos and two printed chassis plates. Each leg has a vertical-axis hip joint for horizontal motion and a horizontal-axis knee joint for lifting and support.

The layout puts the battery below the chassis, the controller and interface electronics between the plates, and the accessory mounting area on top. This keeps the main components accessible while leaving the four corners available for the legs.

![Quadruped assembly](I1.png)

*Assembly overview. Blue parts form the chassis, orange parts form the legs, black parts represent the servos, and gold parts represent the standoffs. The translucent red box marks the reserved coilgun envelope.*

## 1. Geometry and Design Baseline

The coordinate origin is at the centre of the bottom plate's lower face. Positive X points forward, positive Y points left, and positive Z points upward.

| Parameter | v0.1 value |
|---|---:|
| Bottom and top plates | 165 × 80 × 3, corner radius R10 |
| Clear distance between plates | 65 |
| Hip output-axis positions, (x, y) | (±66.5, ±30) |
| Neutral foot positions, (x, y) | Approximately (±100.4, ±63.9) |
| Neutral stance, front-to-rear × left-to-right | 200.8 × 127.8 |
| Ground clearance below the bottom plate | Approximately 60 |
| Ground clearance below the battery envelope | Approximately 41 |
| Top plate upper surface above ground | Approximately 131 |
| Overall height including the reserved upper envelope | Approximately 171 |

The 65 mm plate spacing is measured from the upper face of the bottom plate to the lower face of the top plate. Four M3 standoff assemblies, each made from 40 mm and 25 mm sections, establish this spacing.

**Drawing revision:** The supplied layout image shows an earlier arrangement with 60 mm plate spacing and 12 mm Nucleo standoffs. The v0.1 dimensions in this document use 65 mm plate spacing and 15 mm Nucleo standoffs; use the tables below for assembly heights and clearances.

## 2. Chassis and Leg Structure

The bottom plate carries the four hip servos, the controller stack, the IMU, and the servo power converter. Two hook-and-loop straps suspend the battery beneath it. The top plate provides a mounting grid, supports small modules on its underside, and leaves its front edge available for a head bracket.

### Leg construction

Each leg follows the same mechanical chain:

1. **Hip servo:** The body passes through a rectangular opening in the bottom plate. Its mounting ears attach to the plate with self-tapping screws, and its output horn faces upward at z = 18.4.
2. **Femur link:** A 32 mm horizontal arm, 3 mm thick, attaches to the hip horn through two holes. A 4 mm vertical bracket at its outer end holds the knee servo.
3. **Knee servo:** Its output axis is horizontal and sits 12 mm below the horizontal arm.
4. **Lower leg:** A 4 mm thick link places the rounded foot tip 16 mm outward and 62 mm below the knee axis. The tip radius is R4.5.

The femur's arm and bracket must be combined into one solid before printing.

| Leg | Femur variant | Neutral hip angle |
|---|---|---:|
| Front left | A | 45° |
| Front right | B | −45° |
| Rear left | B | 135° |
| Rear right | A | −135° |

Variant B is the mirror of variant A. All four lower legs use the same part. These angles describe the model's geometric orientation; servo command offsets are set during joint calibration.

### Bottom plate features

| Feature | Position or pattern | Size | Purpose |
|---|---|---|---|
| Four hip-servo openings | Around axes at (±66.5, ±30) | 23.6 × 13.0 | Allow servo bodies to pass through the plate |
| Eight servo-ear pilot holes | Two per opening; nominal spacing 27.8 | Ø1.8 | Secure the servo mounting ears |
| Four chassis-post holes | (±47, ±19) | Ø3.4 | Attach the top-plate standoffs |
| Four battery-strap slots | (±28, ±24) | 20 × 3.5 | Route two hook-and-loop straps |
| Three Nucleo mounting holes | (−13.32, −24.13), (−12.05, 24.13), (38.75, 8.89) | Ø3.4 | Support the controller stack |
| Two cable slots | (±47, 0) | 5 × 12 | Route servo cables below the plate |
| Two cable-tie slots | (±66, 0) | 3.5 × 30 | Secure wiring or the power converter |

The servo-ear spacing is the measurement that determines the final pilot-hole positions; confirm it on the selected servos before printing the plate.

### Top plate features

| Feature | Position or pattern | Size |
|---|---|---|
| Mounting grid | x = −70, −50, −30, −10, 10, 30, 50, 70; y = −30, −10, 10, 30 | 32 holes, Ø3.4 |
| Chassis-post holes | (±47, ±19) | Four holes, Ø3.4 |
| Central cable opening | (0, 0) | 14 × 8 |
| Reserved coilgun envelope | x = −60 to 60; y = −20 to 20 | 120 × 40 × 40, oriented along X |

## 3. Electronics Layout and Vertical Stack

![Plate layouts and side elevation](I2.png)

*Bottom-plate layout, top-plate layout, and side elevation. Dashed outlines identify module locations; the purple dotted outline identifies the interface deck. See the drawing-revision note in Section 1 for the updated heights.*

### Module placement

| Component | Placement | Mounting or orientation |
|---|---|---|
| NUCLEO-G474RE | Above the bottom plate | 15 mm standoffs; ST-LINK and USB face the rear |
| IMU | Near the chassis centre, below the Nucleo | Attached to the bottom plate |
| Interface deck and half-size Perma-Proto | Above the Nucleo | Supported by the controller standoff stack |
| Battery | Below the bottom plate | 70 × 37 × 19 envelope, secured with two straps |
| Servo buck converter | Front of the bottom plate, centred near (66.5, 0) | Envelope up to 40 × 25; secured with cable ties |
| ESP32 | Underside of the top plate, near (−58, 0) | Antenna faces the rear edge |
| MPR121 | Underside of the top plate, near (−18, 0) | Components face downward |
| PAM8302 | Underside of the top plate, near (−20, 27) | Components face downward |
| 28 mm speaker | Underside of the top plate, near (−18, −26) | Suspended below the plate |

The underside modules attach with short standoffs or adhesive mounts. Their positions can be adjusted using the mounting grid. The front edge remains available for the head assembly.

### Stack heights

All heights below use z = 0 at the lower face of the bottom plate. The neutral ground plane is approximately z = −60.1.

| Component or layer | z range |
|---|---:|
| Battery envelope | −19 to 0 |
| Bottom plate | 0 to 3 |
| Nucleo underside headers | 8 to 18 |
| Nucleo PCB | 18 to 20 |
| Nucleo upper headers and sockets | 20 to 30 |
| Interface deck | 45 to 48 |
| Perma-Proto | 51.0 to 52.6 |
| Top plate | 68 to 71 |
| Reserved upper envelope | 71 to 111 |

The stack provides 5 mm below the Nucleo's underside headers, approximately 8.5 mm above fitted Dupont connectors for wire bends, and 15.4 mm between the Perma-Proto and the top plate. Right-angle headers on the Perma-Proto keep connections within this space.

## 4. Mass, Stability, and Joint Loading

The mass estimate uses PLA parts at an effective solid fraction of approximately 65%, a 35 g Nucleo board, a 100 g two-cell 18650 battery assembly, 35 g for wiring and fasteners, and 25 g for head sensors.

### Mass and static stability

| Configuration | Estimated mass | Centre of mass above ground | Lateral tipping angle, four feet grounded |
|---|---:|---:|---:|
| Base robot | 486 g | 78 mm | 39° |
| With 100 g upper payload | 586 g | 91 mm | 35° |
| With 200 g upper payload | 686 g | 100 mm | 33° |

Suspending the battery beneath the chassis lowers the centre of mass. Adding mass above the top plate raises it and reduces the static tipping angle. The brass standoffs account for approximately 72 g of the estimated mass.

### Joint loads

The following estimates use the nominal stance and distribute weight across the supporting legs. The two-leg cases represent the support condition of a trot, before landing impacts are included.

| Total mass and support condition | Knee torque | Bending moment at the hip output shaft |
|---|---:|---:|
| 486 g, four supporting legs | 0.19 kgf·cm | 0.58 kgf·cm |
| 486 g, three supporting legs | 0.26 kgf·cm | 0.78 kgf·cm |
| 486 g, two supporting legs | 0.39 kgf·cm | 1.17 kgf·cm |
| 636 g, two supporting legs | 0.51 kgf·cm | 1.53 kgf·cm |

The hip output shaft is the main mechanical concern because the foot is approximately 48 mm outboard of the hip axis. This offset produces a bending load on the shaft and its support. Knee drive torque and hip-shaft bending are different load cases; a servo's stall-torque rating does not describe its resistance to shaft bending.

A lower body posture also increases the joint load by changing the leg geometry. Posture and gait therefore belong in the actuator evaluation alongside robot mass.

### Servo power demand

Using the source document's cited SG92R stall-current measurement of approximately 650 mA per servo gives:

$$
I_{\mathrm{total}} = 8 \times 0.65 \approx 5.2\ \mathrm{A}
$$

This is an aggregate stall-current case, rather than a normal walking-current estimate. It shows why a nominal 5 A converter leaves no margin against that condition. Final converter selection should use measured current peaks from the chosen servos and gait.

## 5. Parts and Assembly Sequence

### Printed parts

| Part | Quantity |
|---|---:|
| `bottom_plate` | 1 |
| `top_plate` | 1 |
| `pp_deck` | 1 |
| `femur_link_A` | 2 |
| `femur_link_B` | 2 |
| `lower_leg` | 4 |

Parts named with `_ref` or `_placeholder` represent purchased components or reserved volumes and are excluded from the print set.

### Assembly order

1. **Prepare the printed parts.** Combine the two solids in each femur model, then print the chassis plates, interface deck, femurs, and lower legs.
2. **Install the hip servos.** Insert their bodies through the bottom-plate openings and secure the mounting ears.
3. **Assemble the legs.** Fit each femur variant in its assigned corner, install the knee servos, and attach the lower legs.
4. **Install the lower electronics.** Mount the IMU and buck converter, then secure the battery beneath the plate with two straps.
5. **Build the controller stack.** Use 15 mm M3 male–female standoffs below the Nucleo. Above it, use 25 mm standoffs: female–female at two positions and male–female at the third. Fit the interface deck, its 3 mm bosses, and the Perma-Proto above them.
6. **Prepare the top plate.** Attach its underside modules and route their cables while both sides remain accessible.
7. **Close the chassis.** Install the four 65 mm standoff assemblies and attach the top plate.

## 6. Validation and Remaining Design Work

### Recorded CAD checks

The source document records the following checks for the assembly:

- STEP assembly: 75 solids, with no topology errors reported.
- Neutral stance: no component interference reported.
- Hip and knee motion: ±60° sweeps checked, with no collisions reported.

### Measurements and decisions needed for the next revision

| Item | Required action |
|---|---|
| Servo mounting | Measure the actual mounting-ear spacing and confirm the body fit |
| Nucleo mounting | Confirm the board's mounting-hole diameters |
| Component envelopes | Replace placeholders with the selected battery, converter, upper accessory, sensors, speaker, LEDs, and HC-SR04 version |
| Head mounting | Select the head arrangement and add its bracket attachment points |
| Service access | Decide whether to add Ø6 access holes above the interface-deck screws |
| Drawings | Regenerate the layout and side elevation using the v0.1 stack dimensions |
| Actuator and power evaluation | Measure gait current peaks, servo heating, and hip-shaft play on the assembled robot |

## 7. CAD Project Files

The full CAD project described by the source document uses the following structure:

```text
Quadruped_v0_README.md       Project documentation
Quadruped_v0_assembly.step   Complete assembly
parts/                      28 STEP part files, including reference parts
robot_iso.png               Assembly rendering
layout_drawing.png          Plate layouts and side elevation
README.txt                  Quick-start and stack-height notes
source/
    parts.py                Geometry parameters and part generation
    export.py               STEP export
    drawing.py              Layout drawing generation
    render.py               Assembly rendering
```

