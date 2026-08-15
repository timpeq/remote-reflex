# Wiring Guide & Hardware Setup

## 1. Steering Wheel Controls & External Voltage Divider

The ATmega32U4's internal pull-up resistor is quite weak (between 20kΩ and 50kΩ). Automotive steering wheel controls usually use very small resistance values (ranging from 50Ω to 3,000Ω). Because the internal pull-up is so high, it will pull the voltage very close to 0V for all of your buttons, squishing all the ADC readings at the very bottom of the scale. When the values are too squished, electrical noise from your car's alternator or engine can easily cause the Arduino to misread a button press.

**Recommendation:**
Connect a **2.2kΩ or 4.7kΩ resistor** between `5V` and the `A0` pin. Then, connect your steering wheel signal wire directly to `A0`, and the steering wheel ground wire to the Arduino `GND`. 

## 2. Kenwood Wired Remote (NEC Protocol)

Kenwood receivers use a single "Remote" wire (usually Light Blue with a Yellow stripe). They expect to receive an **unmodulated NEC IR signal** on this wire. The radio internally pulls this wire HIGH to around 5V.

To transmit commands, the Arduino must pull this wire LOW to create the pulses (acting as an open-drain/open-collector output). 

**Warning:** Do **not** actively drive the remote wire HIGH with the Arduino (using `digitalWrite(HIGH)` as an OUTPUT), as you could damage the radio or the microcontroller. The code provided correctly handles this by switching the pin between `OUTPUT LOW` (for pulses) and `INPUT` (to float high).

**Wiring:**
- Connect the Kenwood **Light Blue/Yellow** wire directly to Arduino **Pin 9**.
- Connect the Kenwood **Radio Ground** to Arduino **GND**.

## 3. EC11 Rotary Encoder

The EC11 Rotary Encoder provides additional input for volume or menu control. It typically has 5 pins: 3 on one side (Phase A, Ground, Phase B) and 2 on the other (Push Button).

**Wiring:**
- **Phase A (Pin A):** Connect to Arduino Pin `2`.
- **Phase B (Pin B):** Connect to Arduino Pin `3`.
- **Ground (Pin C):** Connect to Arduino `GND`.
- **Switch Pin 1:** Connect to Arduino Pin `4`.
- **Switch Pin 2:** Connect to Arduino `GND`.

## Complete Wiring Diagram

![Wiring Schematic](./wiring_diagram.svg)
*(Diagram generated from `wiring_diagram.mmd` during build)*