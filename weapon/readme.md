# Weapon Circuit Operation and Energy Estimate

![Circuit diagram](./I1.png)

*Figure 1. Self-oscillating step-up circuit, capacitor charging circuit, and electromagnetic coil.*

This circuit uses a 3 V DC battery to charge a capacitor through a self-oscillating step-up circuit. The capacitor then discharges through a coil to produce a magnetic field that can accelerate a magnet.

The operation consists of three main stages: producing a changing magnetic field, charging the capacitor, and releasing its stored energy.

## 1. Converting DC into a Changing Magnetic Field

A constant DC current produces a constant magnetic field, which cannot continuously induce voltage in a transformer. This circuit uses transistor Q1 and feedback winding L1 to repeatedly switch the current in winding L2 on and off. Resistor R1 limits the transistor’s base current.

With suitable winding polarities and component values, magnetic feedback causes Q1 to alternate between conduction and cutoff:

1. When Q1 conducts, current builds up in L2 and changes the magnetic flux in the core.
2. L1 couples this magnetic change back to Q1’s base, influencing its conduction.
3. As the circuit moves into cutoff, the current and magnetic flux decrease.
4. The feedback circuit allows the process to repeat, producing continuous oscillation.

The current in L2 is therefore **pulsed DC, not sinusoidal AC**. However, the magnetic flux repeatedly rises and falls, inducing voltage pulses of opposite polarities in the transformer windings.

The winding polarities are essential: incorrect connections may prevent oscillation. The original diagram does not specify these polarities.

## 2. Stepping Up the Voltage

L1, L2, and L3 are assumed to share a magnetic core. The changing magnetic flux induces a voltage in L3 according to Faraday’s law:

$$
V_3=-N_3\frac{d\Phi}{dt}
$$

where:

- \(V_3\) is the induced voltage in L3.
- \(N_3\) is the number of turns in L3.
- \(\Phi\) is the magnetic flux through each turn.

For ideal coupled windings, the induced voltages follow the turns ratio:

$$
\frac{|V_3|}{|V_2|}\approx\frac{N_3}{N_2}
$$

If L3 has more turns than L2, it produces a higher induced voltage for the same rate of magnetic flux change. Rapid changes in flux when Q1 switches off can also generate substantial voltage pulses.

However, the voltage across L2 is a switching waveform, not a constant 3 V. The final output therefore depends on the winding arrangement, switching behavior, losses, and load. It cannot be calculated simply by multiplying the battery voltage by the turns ratio.

## 3. Charging the Capacitor

During charging, **S1 is closed and S2 is open**.

Whenever a positive voltage pulse from L3 exceeds the capacitor voltage plus the forward voltage drops of D1 and D2, current flows through D1 and D2 into capacitor C1.

The components perform the following functions:

| Component | Function |
|---|---|
| D1 | Rectifies the pulses and prevents the capacitor from discharging back through L3 |
| D2 | Acts as a charging indicator when sufficient current flows through it |
| C1 | Stores the electrical energy delivered by successive pulses |

The charging condition is approximately:

$$
V_3>U_C+U_{F,D1}+U_{F,D2}
$$

Repeated charging pulses gradually increase the voltage across C1. Between pulses, D1 blocks reverse current, although the indicator branch and capacitor leakage can still consume stored energy.

The capacitance is:

$$
C=470\,\mu\mathrm{F}=470\times10^{-6}\,\mathrm{F}
$$

The capacitance affects the charging rate and stored energy, but it does not independently determine the final charging voltage.

## 4. The Role of DW

DW is a Zener diode connected in series with resistor R2 and LED D3 across the capacitor.

When the capacitor voltage exceeds approximately the Zener voltage plus D3’s forward voltage, this branch begins to conduct appreciably and D3 lights up. Resistor R2 limits the current.

Once DW is operating in its breakdown region, the branch current is approximately:

$$
I_{\mathrm{indicator}}
\approx
\frac{U_C-U_Z-U_{F,D3}}{R_2}
$$

where:

- \(U_C\) is the capacitor voltage.
- \(U_Z\) is the Zener voltage.
- \(U_{F,D3}\) is the forward voltage of D3.
- \(R_2=4.7\,\mathrm{k\Omega}\).

This branch provides a voltage indication and consumes increasing current as the capacitor voltage rises.

**DW does not automatically stop charging or hold the capacitor exactly at its Zener voltage**, because R2 and D3 are connected in series with it. The final voltage depends on the balance between charging current and the current consumed by the output circuit.

## 5. Assumptions for the Estimate

The original diagram does not specify the transformer turns, magnetic core, transistor model, or Zener voltage. Therefore, the following calculation uses an assumed operating point rather than a fully determined circuit model.

| Parameter | Assumed value |
|---|---:|
| Battery voltage | 3 V |
| Average charging current delivered through D1 and D2 near the final voltage | 2 mA |
| Zener voltage of DW | 12 V |
| Forward voltage of D3 | 2 V |
| R2 | 4.7 kΩ |
| C1 | 470 μF |
| Capacitor leakage | Neglected |
| Charging state | S1 closed, S2 open |

The assumed 2 mA is the average current delivered after D1 and D2. Their forward voltage drops therefore do not need to be subtracted again in the current-balance calculation.

## 6. Estimated Final Capacitor Voltage

The capacitor voltage changes according to the difference between charging current and the current consumed by the output circuit:

$$
C\frac{dU_C}{dt}
=
I_{\mathrm{charge}}
-
I_{\mathrm{indicator}}
-
I_{\mathrm{leakage}}
$$

Ignoring leakage, the voltage settles when:

$$
I_{\mathrm{charge}}=I_{\mathrm{indicator}}
$$

Using the assumed values:

$$
0.002=\frac{U_C-12-2}{4700}
$$

Therefore:

$$
U_C=12+2+(0.002\times4700)
$$

$$
\boxed{U_C\approx23.4\,\mathrm{V}}
$$

At this voltage, the required output power is:

$$
P_{\mathrm{out}}=U_CI_{\mathrm{charge}}
=23.4\times0.002
=0.0468\,\mathrm{W}
$$

For an assumed conversion efficiency of 40%, the battery current would be:

$$
I_{\mathrm{battery}}
=
\frac{P_{\mathrm{out}}}{\eta V_{\mathrm{battery}}}
=
\frac{0.0468}{0.40\times3}
\approx0.039\,\mathrm{A}
$$

This corresponds to approximately **39 mA**, making the assumed operating point consistent with a small battery-powered circuit in terms of power requirements. Whether the actual components can achieve it still requires measurement or circuit simulation.

## 7. Energy Stored in the Capacitor

The electrical energy stored in a capacitor is:

$$
E=\frac12CU_C^2
$$

Substituting the specified capacitance and estimated voltage:

$$
E=\frac12(470\times10^{-6})(23.4)^2
$$

$$
E=0.1286766\,\mathrm{J}
$$

Therefore:

$$
\boxed{E\approx0.129\,\mathrm{J}}
$$

This value is the energy available from the capacitor if it discharges completely from 23.4 V to zero.

## 8. Discharging Through the Coil

Closing S2 connects capacitor C1 to coil L4. The capacitor drives a transient current through the coil, producing a magnetic field.

The force on the magnet depends on its magnetic orientation, position, and the spatial variation of the field. The timing of the current also matters: the magnetic force does not necessarily accelerate the magnet throughout its entire motion.

During discharge, energy can be transferred into:

- The magnet’s kinetic energy.
- Heat in the coil, capacitor, switch, and connecting wires.
- Remaining electromagnetic energy.
- Other mechanical and electrical losses.

Therefore, complete conversion into the magnet’s motion is an ideal assumption.

## 9. Ideal Speed of a 5 g Magnet

Assume that:

- The magnet starts at rest.
- Its mass is \(5\,\mathrm{g}=0.005\,\mathrm{kg}\).
- All the capacitor’s stored energy becomes the magnet’s translational kinetic energy.
- The battery supplies no additional energy during acceleration.

By conservation of energy:

$$
\frac12mv^2=E
$$

Solving for speed:

$$
v=\sqrt{\frac{2E}{m}}
$$

Substituting the calculated energy and magnet mass:

$$
v=\sqrt{\frac{2\times0.1286766}{0.005}}
$$

$$
\boxed{v\approx7.17\,\mathrm{m/s}}
$$

In kilometres per hour:

$$
v\approx7.17\times3.6
\approx25.8\,\mathrm{km/h}
$$

## 10. Estimated Results

| Quantity | Estimated value |
|---|---:|
| Final capacitor voltage | 23.4 V |
| Capacitor energy | 0.129 J |
| Magnet mass | 5 g |
| Ideal magnet speed at complete energy conversion | 7.17 m/s |
| Equivalent ideal speed | 25.8 km/h |

These results depend on the assumed charging current and Zener voltage. The calculated speed is an ideal energy-based upper limit for this operating point, not a prediction of measured performance. Actual speed will be lower because of losses and incomplete energy transfer.