# Wiring Guide & Hardware Setup

## 1. Steering Wheel Controls & External Voltage Divider

The ATmega32U4's internal pull-up resistor is quite weak (between 20kΩ and 50kΩ). Automotive steering wheel controls usually use very small resistance values (ranging from 50Ω to 3,000Ω). Because the internal pull-up is so high, it will pull the voltage very close to 0V for all of your buttons, squishing all the ADC readings at the very bottom of the scale. When the values are too squished, electrical noise from your car's alternator or engine can easily cause the Arduino to misread a button press.

**Recommendation:**
Connect a **2.2kΩ or 4.7kΩ resistor** between `5V` and the `A0` pin. Then, connect your steering wheel signal wire directly to `A0`, and the steering wheel ground wire to the Arduino `GND`. 

## 2. MCP4151 Digital Potentiometer

The MCP4151 is an 8-pin IC. Because it only has 8 pins, the SPI Data In (SDI) and Data Out (SDO) are multiplexed onto a single pin. Since we are only *writing* to the digital potentiometer (and never reading its state back), we only need to connect it to the Arduino's `MOSI` pin.

Kenwood receivers use a single "Remote" wire (usually Blue with a Yellow stripe). They measure the resistance between this wire and Ground to determine which button was pressed. Therefore, we wire the digital potentiometer as a **rheostat** (variable resistor) by tying the wiper to the Kenwood wire and Terminal A to Ground.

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

### Pin Breakdown:
- **Pin 1 (CS):** Connect to Arduino Pin `10`.
- **Pin 2 (SCK):** Connect to Arduino Pin `15`.
- **Pin 3 (SDI/SDO):** Connect to Arduino Pin `16`.
- **Pin 4 (VSS):** Connect to Arduino `GND`.
- **Pin 5 (P0A):** Connect to Arduino `GND`.
- **Pin 6 (P0W):** Connect to the Kenwood remote wire (Blue/Yellow).
- **Pin 7 (P0B):** Connect this directly to Pin 6 (P0W) to prevent the unused terminal from floating, or just leave it disconnected.
- **Pin 8 (VDD):** Connect to Arduino `5V`.

### Analog Input Breakdown:
- **Pull-up Resistor:** One leg goes to `5V`, the other leg goes to `A0`.
- **Steering Wheel Signal:** Connect to `A0`.
- **Steering Wheel Ground:** Connect to Arduino `GND`.
*(This forms a standard voltage divider where the steering wheel buttons pull the 5V signal toward ground).*