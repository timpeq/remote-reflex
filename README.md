# Remote Reflex

Remote Reflex is a universal steering wheel control bridge built for the Arduino Pro Micro (ATmega32U4). It acts as a translator between resistive steering wheel buttons (e.g., from an '08 Grand Prix) / an EC11 rotary encoder, and an aftermarket head unit (specifically designed for Kenwood receivers). It uses a bit-banged unmodulated NEC protocol to send digital commands directly to the radio's wired remote input.

## Features

- **Analog Steering Wheel Controls**: Maps up to 8 customizable resistance bands (ADC values) to specific output commands.
- **Rotary Encoder Support**: Uses hardware interrupts for precise, missed-pulse-free quadrature decoding (EC11 encoder) for Volume Up/Down, plus a digital input for the encoder button (e.g., Mute).
- **Dynamic Configuration**: A non-blocking Serial interface (115200 baud) allows real-time tuning and saving of ADC windows and output hex codes directly to the Arduino's EEPROM. No recompilation is required to tweak your button mapping.
- **"Hold" Emulation**: Distinguishes between standard button presses and "held down" buttons (like holding Volume Up).

## Hardware Requirements

- **Microcontroller**: Arduino Pro Micro (ATmega32U4)
- **Encoder**: EC11 Rotary Encoder with push button

### Pin Connections

| Component | Arduino Pin | Notes |
| :--- | :--- | :--- |
| Kenwood Remote | `10` | Open-Drain Digital Output (NEC Protocol) |
| Encoder Pin A | `2` | Hardware Interrupt (Quadrature A) |
| Encoder Pin B | `3` | Hardware Interrupt (Quadrature B) |
| Encoder Button | `4` | Digital Input (Internal Pull-up) |
| Steering Wheel | `A0` | Analog Input (Internal Pull-up enabled) |

## Dependencies & Environment Setup

This project uses [Nix](https://nixos.org/) for a fully reproducible development environment, wrapping `arduino-cli` and all necessary dependencies.

1. **Enter the Nix development environment**:
   ```bash
   nix develop
   ```
   *Note: All following commands should be run inside this Nix shell.*

2. **Initialize Arduino Libraries** (First time only):
   This downloads the AVR core and required libraries (`Encoder`, `SPI`).
   ```bash
   make setup
   ```

### Troubleshooting: `bwrap: setting up uid map: Permission denied`

If you encounter this error during `make setup`, it means your Linux distribution (likely Ubuntu 23.10+ or Debian) restricts unprivileged user namespaces by default. Nix relies on `bubblewrap` (bwrap) to run the pre-compiled AVR toolchains downloaded by `arduino-cli`.

You can temporarily allow unprivileged user namespaces by running this command in a new terminal window (outside the Nix shell):

**For Ubuntu 23.10 / 24.04+:**
```bash
sudo sysctl -w kernel.apparmor_restrict_unprivileged_userns=0
```

**For Debian / Older Ubuntu:**
```bash
sudo sysctl -w kernel.unprivileged_userns_clone=1
```
*(After doing this, run `make setup` again).*

## Building and Deploying

1. **Compile the firmware**:
   ```bash
   make build
   ```

2. **Upload to the Arduino Pro Micro**:
   Ensure the Arduino is plugged in via USB (defaults to `/dev/ttyACM0`).
   ```bash
   make upload
   ```

## Testing & Configuration

Because steering wheel resistance ladders vary, the firmware includes a live serial configuration tool.

1. **Open the Serial Monitor**:
   ```bash
   make monitor
   ```
   *(Ensure your terminal is set to 115200 baud if using a different serial monitor).*

2. **View Available Commands**:
   Type `help` to see the available commands.

3. **Calibrate Analog Buttons**:
   - Type `read` and press `Enter`. The monitor will print the current ADC value continuously for 5 seconds.
   - Press and hold a button on your steering wheel to see what ADC value it produces (e.g., it fluctuates between `210` and `220`).
   - Use the `set a` command to map this button to a Kenwood NEC command code. 
     - **Format**: `set a <id> <minADC> <maxADC> <code_hex> <repeatable>`
     - **Example**: `set a 0 200 230 14 1` (Assigns ID 0 to trigger code 0x14 when the ADC is between 200-230, and makes it repeatable when held).

4. **Calibrate Rotary Encoder**:
   - Use the `set r` command to configure the rotary encoder.
   - **Format**: `set r <id> <code_hex> <repeatable>`
   - **IDs**: `0` = Clockwise, `1` = Counter-Clockwise, `2` = Button.
   - **Example**: `set r 0 14 1` (Assigns Clockwise rotation to output code 0x14, and makes it repeatable).

5. **Save to EEPROM**:
   Once you have mapped your buttons, type `save` to write the configuration to the device's EEPROM. It will persist across reboots.
