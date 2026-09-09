# Remote Reflex V2

Remote Reflex is a universal steering wheel control bridge built for the Arduino Pro Micro (ATmega32U4). It acts as a highly configurable translator between physical steering wheel inputs (resistive buttons, CAN bus [planned], EC11 rotary encoders) and aftermarket head units (Kenwood, Pioneer, Sony, etc.). 

## Features

- **Multi-Protocol Output:** Supports direct bit-banged NEC IR protocol for Kenwood units (via a single wire), and SPI-controlled Digital Potentiometers (MCP4151) for Pioneer/Sony units that require physical resistance changes.
- **Human-Readable Configurations:** Configure your buttons using real-world **Ohms** instead of raw ADC values. The system automatically calculates the correct ADC windows based on your hardware pull-up resistor.
- **Modular Presets:** Includes a built-in preset engine (e.g., load GM '04-'08 button maps mapped directly to Kenwood codes or Pioneer resistances with a single command).
- **Rotary Encoder Support:** Uses hardware interrupts for precise, missed-pulse-free quadrature decoding (EC11 encoder) for Volume Up/Down, plus a digital input for the encoder button. The queue engine is heavily optimized to clear rapid volume changes quickly.
- **Dynamic Serial UI:** A non-blocking Serial interface (115200 baud) allows real-time tuning, testing, and saving of configurations directly to the Arduino's EEPROM.

## Hardware Requirements

- **Microcontroller**: Arduino Pro Micro (ATmega32U4)
- **Encoder**: EC11 Rotary Encoder with push button
- **Optional**: MCP4151 Digital Potentiometer (for Pioneer/Sony support)

### Pin Connections

| Component | Arduino Pin | Notes |
| :--- | :--- | :--- |
| Kenwood Remote | `9` | Open-Drain Digital Output (NEC Protocol) |
| Pioneer/Sony Digipot CS | `10` | Chip Select for MCP4151 (uses standard SCK/MOSI/MISO) |
| Encoder Pin A | `2` | Hardware Interrupt (Quadrature A) |
| Encoder Pin B | `3` | Hardware Interrupt (Quadrature B) |
| Encoder Button | `4` | Digital Input (Internal Pull-up) |
| Steering Wheel | `A1` | Analog Input (Internal Pull-up enabled) |

See the [WIRING_DIAGRAM.md](./WIRING_DIAGRAM.md)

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

3. **Load a Preset**:
   - You can instantly map a known car to a known radio.
   - **Example**: `preset gm kenwood` or `preset gm pioneer`
   - Don't forget to run `save` afterward!

4. **Calibrate Analog Buttons (Ohms)**:
   - Type `read` to see live ADC and computed Ohms values as you press buttons on your steering wheel.
   - Use the `set a_ohms` command to map a button using its target resistance.
   - **Format**: `set a_ohms <id> <target_ohms> <tol_ohms> <payload> <repeatable>`
   - **Example**: `set a_ohms 0 1400 150 0x14 1` (Maps ~1400 Ohms to output payload `0x14` for Kenwood, repeatable).

5. **Change Output Mode & Settings**:
   - `set pullup <ohms>`: Adjust the value of your hardware pull-up resistor to calibrate the Ohms math (default 2700).
   - `set v <0-2>`: Adjust verbosity (0=Quiet, 1=Actions, 2=Debug).

6. **Save to EEPROM**:
   Once you have mapped your buttons, type `save` to write the configuration to the device's EEPROM. It will persist across reboots.

---

## Roadmap

See [ROADMAP.md](./ROADMAP.md) for future plans, including CAN Bus integration, USB HID emulation, and the transition to an ESP32 modular architecture.

## License

Remote Reflex is released under the [MIT License](LICENSE).

### Third-party notices

| Component | Author | License |
| :--- | :--- | :--- |
| [Encoder](https://github.com/PaulStoffregen/Encoder) | Paul Stoffregen / PJRC | MIT |
| Arduino AVR core, `EEPROM`, `SPI` | Arduino | LGPL-2.1 |
| [arduino-cli](https://github.com/arduino/arduino-cli) | Arduino | GPL-3.0 (build tool only, not linked) |

The Arduino AVR core is LGPL-2.1 and is statically linked into the compiled
sketch. If you hand someone a prebuilt `.hex` on its own, pair it with a link to
the source at that revision. Distributing this repository as source satisfies the
requirement on its own.

NEC is an infrared remote control protocol; Kenwood, Pioneer and Sony are
trademarks of their respective owners. Remote Reflex is an independent project
with no affiliation to any of them, and the command mappings it ships were
determined by observation of hardware the author owns.

### Credits

- **Paul Stoffregen** for the `Encoder` library, which is why the quadrature
  decoding does not drop pulses
- **Ken Shirriff** and the wider IR reverse-engineering community, whose published
  NEC protocol timings this implementation is built on
- The car audio forum posters who documented resistor ladder values for factory
  steering wheel controls years before I needed them

Development was AI-assisted, primarily with Google Antigravity.
