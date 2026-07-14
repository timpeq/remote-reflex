#include <EEPROM.h>
#include <Encoder.h>

/*
 * Universal Steering Wheel Control Bridge (NEC Protocol Version)
 * 
 * Hardware:
 * - Arduino Pro Micro (ATmega32U4)
 * - EC11 Rotary Encoder (Pins 2, 3 for quadrature, Pin 4 for button)
 * - Steering Wheel Controls Analog Input (Pin A0)
 * - Kenwood Wired Remote Output (Pin 10) - Open Drain
 * 
 * Target: Kenwood Receiver via Light Blue/Yellow wire
 */

#define EEPROM_MAGIC 0xCAFE
#define EEPROM_OFFSET 0

// Hardware Pins
#define PIN_REMOTE 10
#define PIN_ENCODER_A 2
#define PIN_ENCODER_B 3
#define PIN_ENCODER_BTN 4
#define PIN_ANALOG A0

#define KENWOOD_ADDR 0xB9

// Common Kenwood Codes for Reference:
// Vol+: 0x14, Vol-: 0x15, Mute: 0x16, SRC: 0x13, Track+: 0x0B, Track-: 0x0A

// Data Structures
struct AnalogButton {
    int minADC;
    int maxADC;
    uint8_t kenwoodCode;
    bool repeatable;
};

struct RotaryAction {
    uint8_t kenwoodCode;
    bool repeatable;
};

struct Config {
    uint16_t magic_byte;
    AnalogButton analog[8];
    RotaryAction rotary[3]; // 0: CW, 1: CCW, 2: BTN
};

Config config;
Encoder myEnc(PIN_ENCODER_A, PIN_ENCODER_B);

// Global State
long oldPosition = 0;
bool lastEncoderBtnState = HIGH;
bool encoderBtnActive = false;
unsigned long encoderBtnDebounceTime = 0;

int lastAnalogMatch = -1;
int debouncedAnalogMatch = -1;
unsigned long lastAnalogDebounceTime = 0;

unsigned long lastRepeatTime = 0;
uint8_t currentRepeatCode = 0;
bool outputIsActive = false;
bool testMode = false;
int pendingRotaryPulses = 0;

// --- Kenwood NEC Protocol ---

void mark(int time) {
    pinMode(PIN_REMOTE, OUTPUT);
    digitalWrite(PIN_REMOTE, LOW);
    delayMicroseconds(time);
}

void space(int time) {
    pinMode(PIN_REMOTE, INPUT); // Float high
    delayMicroseconds(time);
}

void sendKenwoodCommand(uint8_t command) {
    uint32_t data = 0;
    data |= ((uint32_t)KENWOOD_ADDR) << 0;
    data |= ((uint32_t)(~KENWOOD_ADDR & 0xFF)) << 8;
    data |= ((uint32_t)command) << 16;
    data |= ((uint32_t)(~command & 0xFF)) << 24;

    // Leader code
    mark(9000);
    space(4500);
    
    // 32 bits of data
    for (int i = 0; i < 32; i++) {
        if (data & (1UL << i)) {
            // Bit 1
            mark(560);
            space(1690);
        } else {
            // Bit 0
            mark(560);
            space(560);
        }
    }
    // Stop bit
    mark(560);
    space(0); // Return to idle (floating)
}

void sendKenwoodRepeat() {
    mark(9000);
    space(2250);
    mark(560);
    space(0);
}

void triggerOutput(uint8_t code, bool repeatable, bool isPhysicalHold, const String& sourceName) {
    unsigned long now = millis();
    
    if (testMode) {
        if (!outputIsActive) {
            Serial.print("TEST: [");
            Serial.print(sourceName);
            Serial.print("] -> Code: 0x");
            Serial.println(code, HEX);
        }
        // In test mode we simulate the delay but don't actually bitbang to keep serial clean
        if (!outputIsActive) {
            outputIsActive = true;
            lastRepeatTime = now;
        } else if (repeatable && isPhysicalHold && (now - lastRepeatTime > 108)) {
            lastRepeatTime = now;
        }
        return;
    }
    
    TXLED1;
    RXLED1;
    
    if (!outputIsActive) {
        // First press, send full command
        sendKenwoodCommand(code);
        outputIsActive = true;
        currentRepeatCode = code;
        lastRepeatTime = now;
    } else if (repeatable && isPhysicalHold) {
        // Already active, check if it's time for a repeat pulse (108ms interval for NEC)
        if (now - lastRepeatTime >= 108) {
            sendKenwoodRepeat();
            lastRepeatTime = now;
        }
    }
    
    TXLED0;
    RXLED0;
}

// --- Configuration Setup ---

void initDefaultConfig() {
    config.magic_byte = EEPROM_MAGIC;
    
    // Default Analog config for 2004-2008 GM/Pontiac vehicles (8 buttons)
    // Assumes a 2.7k ohm pull-up resistor to 5V.
    // Windows are spaced out, but might need fine tuning with the 'read' and 'set' commands.
    
    config.analog[0] = {20, 70, 0x14, true};    // Vol Up
    config.analog[1] = {80, 130, 0x15, true};   // Vol Down
    config.analog[2] = {180, 240, 0x0B, true};  // Skip Up / Next
    config.analog[3] = {280, 350, 0x0A, true};  // Skip Down / Prev
    config.analog[4] = {400, 480, 0x0E, false}; // Play/Pause
    config.analog[5] = {500, 580, 0x13, false}; // Band/Source
    config.analog[6] = {620, 700, 0x0C, false}; // Preset (Mapped to Folder/Tuner Down)
    config.analog[7] = {740, 840, 0x16, false}; // Mute
    
    // Default Rotary config
    config.rotary[0] = {0x14, true};   // CW: Vol Up
    config.rotary[1] = {0x15, true};   // CCW: Vol Down
    config.rotary[2] = {0x16, false};  // BTN: Mute
    
    EEPROM.put(EEPROM_OFFSET, config);
}

void loadConfig() {
    EEPROM.get(EEPROM_OFFSET, config);
    if (config.magic_byte != EEPROM_MAGIC) {
        Serial.println("First run detected. Initializing default config...");
        initDefaultConfig();
    }
}

void printConfig() {
    Serial.println("--- Current Configuration ---");
    for (int i=0; i<8; i++) {
        Serial.print("Analog "); Serial.print(i);
        Serial.print(": Min="); Serial.print(config.analog[i].minADC);
        Serial.print(" Max="); Serial.print(config.analog[i].maxADC);
        Serial.print(" Code=0x"); Serial.print(config.analog[i].kenwoodCode, HEX);
        Serial.print(" Rep="); Serial.println(config.analog[i].repeatable ? "Yes" : "No");
    }
    const char* rotNames[] = {"CW", "CCW", "BTN"};
    for (int i=0; i<3; i++) {
        Serial.print("Rotary "); Serial.print(rotNames[i]);
        Serial.print(": Code=0x"); Serial.print(config.rotary[i].kenwoodCode, HEX);
        Serial.print(" Rep="); Serial.println(config.rotary[i].repeatable ? "Yes" : "No");
    }
}

// --- Input Handling ---

void handleAnalog() {
    int adc = analogRead(PIN_ANALOG);
    int currentMatch = -1;
    
    for (int i=0; i<8; i++) {
        if (config.analog[i].minADC <= config.analog[i].maxADC) {
            if (adc >= config.analog[i].minADC && adc <= config.analog[i].maxADC) {
                currentMatch = i;
                break;
            }
        }
    }
    
    if (currentMatch != lastAnalogMatch) {
        lastAnalogDebounceTime = millis();
    }
    
    if ((millis() - lastAnalogDebounceTime) > 50) {
        if (currentMatch != debouncedAnalogMatch) {
            // Button state changed
            debouncedAnalogMatch = currentMatch;
            
            if (debouncedAnalogMatch != -1) {
                // New button pressed
                triggerOutput(config.analog[debouncedAnalogMatch].kenwoodCode, 
                              config.analog[debouncedAnalogMatch].repeatable, true, 
                              "Analog " + String(debouncedAnalogMatch));
            } else {
                // Button released
                outputIsActive = false;
            }
        } else if (debouncedAnalogMatch != -1) {
            // Button is being held
            if (config.analog[debouncedAnalogMatch].repeatable) {
                triggerOutput(config.analog[debouncedAnalogMatch].kenwoodCode, true, true, 
                              "Analog " + String(debouncedAnalogMatch));
            }
        }
    }
    lastAnalogMatch = currentMatch;
}

void handleRotary() {
    long newPos = myEnc.read();
    
    int delta = (newPos - oldPosition) / 4;
    if (delta != 0) { 
        pendingRotaryPulses += delta;
        oldPosition += delta * 4;
    }
    
    bool btnState = digitalRead(PIN_ENCODER_BTN);
    if (btnState != lastEncoderBtnState) {
        encoderBtnDebounceTime = millis();
    }
    
    if ((millis() - encoderBtnDebounceTime) > 50) {
        if (btnState != encoderBtnActive) {
            encoderBtnActive = btnState;
            if (encoderBtnActive == LOW) {
                triggerOutput(config.rotary[2].kenwoodCode, config.rotary[2].repeatable, true, "Rotary BTN");
            } else {
                // If it was the only thing pressed, release
                if (debouncedAnalogMatch == -1) {
                    outputIsActive = false;
                }
            }
        } else if (encoderBtnActive == LOW) {
            if (config.rotary[2].repeatable) {
                triggerOutput(config.rotary[2].kenwoodCode, true, true, "Rotary BTN");
            }
        }
    }
    lastEncoderBtnState = btnState;
}

void handleSerialUI() {
    if (Serial.available()) {
        String cmd = Serial.readStringUntil('\n');
        cmd.trim();
        if (cmd == "help") {
            Serial.println("Commands:");
            Serial.println("  show       - Show current config");
            Serial.println("  read       - Print ADC values for 5 seconds");
            Serial.println("  test       - Toggle Test Mode (prints commands instead of sending)");
            Serial.println("  set a <id> <min> <max> <code_hex> <rep> - Set analog config (e.g., set a 0 100 200 14 1)");
            Serial.println("  set r <id> <code_hex> <rep>             - Set rotary config (id 0=CW, 1=CCW, 2=BTN)");
            Serial.println("  save       - Save current config to EEPROM");
            Serial.println("  reset      - Factory reset to GM defaults (requires saving after)");
        } else if (cmd == "show") {
            printConfig();
        } else if (cmd == "read") {
            Serial.println("Reading ADC for 5 seconds...");
            unsigned long start = millis();
            while (millis() - start < 5000) {
                Serial.println(analogRead(PIN_ANALOG));
                delay(100);
            }
            Serial.println("Done.");
        } else if (cmd == "test") {
            testMode = !testMode;
            Serial.print("Test Mode is now: ");
            Serial.println(testMode ? "ON" : "OFF");
        } else if (cmd.startsWith("set a ")) {
            int id, minV, maxV, rep;
            unsigned int codeHex;
            if (sscanf(cmd.c_str(), "set a %d %d %d %x %d", &id, &minV, &maxV, &codeHex, &rep) == 5) {
                if (id >= 0 && id < 8) {
                    config.analog[id].minADC = minV;
                    config.analog[id].maxADC = maxV;
                    config.analog[id].kenwoodCode = (uint8_t)codeHex;
                    config.analog[id].repeatable = (rep > 0);
                    Serial.println("Analog config updated. Run 'save' to commit.");
                } else {
                    Serial.println("Invalid ID (must be 0-7)");
                }
            } else {
                Serial.println("Parse error. Usage: set a <id> <min> <max> <code_hex> <rep>");
            }
        } else if (cmd.startsWith("set r ")) {
            int id, rep;
            unsigned int codeHex;
            if (sscanf(cmd.c_str(), "set r %d %x %d", &id, &codeHex, &rep) == 3) {
                if (id >= 0 && id < 3) {
                    config.rotary[id].kenwoodCode = (uint8_t)codeHex;
                    config.rotary[id].repeatable = (rep > 0);
                    Serial.println("Rotary config updated. Run 'save' to commit.");
                } else {
                    Serial.println("Invalid ID (must be 0-2)");
                }
            } else {
                Serial.println("Parse error. Usage: set r <id> <code_hex> <rep>");
            }
        } else if (cmd == "save") {
            EEPROM.put(EEPROM_OFFSET, config);
            Serial.println("Config saved to EEPROM.");
        } else if (cmd == "reset") {
            initDefaultConfig();
            Serial.println("Config reset to GM defaults! Run 'save' to commit to EEPROM.");
        } else if (cmd.length() > 0) {
            Serial.println("Unknown command. Type 'help'.");
        }
    }
}

// --- Main Arduino Loop ---

void setup() {
    Serial.begin(115200);
    
    // Init Kenwood Remote Pin (Tri-state/Floating initially)
    pinMode(PIN_REMOTE, INPUT);
    
    // Init Rotary Encoder
    oldPosition = myEnc.read();
    pinMode(PIN_ENCODER_BTN, INPUT_PULLUP);
    
    // Init Analog
    pinMode(PIN_ANALOG, INPUT_PULLUP);
    
    loadConfig();
    
    TXLED0;
    RXLED0;
    
    delay(2000);
    Serial.println("Universal Steering Wheel Bridge (NEC Protocol) initialized.");
    Serial.println("Type 'help' for configuration commands.");
}

void loop() {
    handleAnalog();
    handleRotary();
    handleSerialUI();
    
    // Output Rotary Pulses
    // We send them as non-repeated discrete commands, spaced out by the minimum delay (110ms)
    // so the radio doesn't drop them.
    if (pendingRotaryPulses != 0 && !outputIsActive && (millis() - lastRepeatTime > 110)) {
        if (pendingRotaryPulses > 0) {
            triggerOutput(config.rotary[0].kenwoodCode, false, false, "Rotary CW");
            pendingRotaryPulses--;
        } else {
            triggerOutput(config.rotary[1].kenwoodCode, false, false, "Rotary CCW");
            pendingRotaryPulses++;
        }
        // Force output to inactive so we don't hold it, allowing the next pulse in 110ms
        outputIsActive = false; 
    }
}
