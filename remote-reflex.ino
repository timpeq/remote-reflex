#include <EEPROM.h>
#include <Encoder.h>
#include <SPI.h>

/*
 * Universal Steering Wheel Control Bridge V2
 * 
 * Hardware:
 * - Arduino Pro Micro (ATmega32U4)
 * - EC11 Rotary Encoder (Pins 2, 3 for quadrature, Pin 4 for button)
 * - Steering Wheel Controls Analog Input (Pin A1)
 * - Kenwood Wired Remote Output (Pin 9) - Open Drain
 * - Pioneer/Sony Digipot CS (Pin 10), plus SCK/MOSI/MISO
 */

#define EEPROM_MAGIC 0xC0F4
#define EEPROM_OFFSET 0

// Hardware Pins
#define PIN_REMOTE 9
#define PIN_DIGIPOT_CS 10
#define PIN_ENCODER_A 2
#define PIN_ENCODER_B 3
#define PIN_ENCODER_BTN 4
#define PIN_ANALOG A1

#define KENWOOD_ADDR 0xB9

enum OutputMode {
    MODE_KENWOOD_NEC = 0,
    MODE_PIONEER_DIGIPOT = 1
};

struct ActionCommand {
    uint32_t payload; // Generic payload: NEC Hex or Digipot Ohms
    bool repeatable;
};

struct AnalogButton {
    int minADC;
    int maxADC;
    ActionCommand action;
    bool active;
};

struct RotaryAction {
    ActionCommand action;
};

struct Config {
    uint16_t magic_byte;
    uint8_t verbosity; // 0=Quiet, 1=Actions, 2=Debug
    uint8_t outputMode;
    
    // Hardware params for human-input calculations
    uint16_t pullupResistorOhms;
    uint32_t digipotMaxOhms;
    uint16_t digipotWiperOhms;
    
    AnalogButton analog[8];
    RotaryAction rotary[3]; // 0: CW, 1: CCW, 2: BTN
};

Config config;
Encoder myEnc(PIN_ENCODER_A, PIN_ENCODER_B);

// Global State
long oldPosition = 0;
bool lastEncoderBtnState = HIGH;
bool debouncedEncoderBtnState = HIGH;
unsigned long encoderBtnDebounceTime = 0;

int lastAnalogMatch = -1;
int debouncedAnalogMatch = -1;
unsigned long lastAnalogDebounceTime = 0;

unsigned long lastRepeatTime = 0;
uint32_t currentRepeatPayload = 0;
bool outputIsActive = false;
bool testMode = false;
int pendingRotaryPulses = 0;
bool lastCommandWasFull = true;

// --- Math Helpers ---

uint32_t adcToOhms(int adc) {
    if (adc >= 1023) return 999999; 
    if (adc <= 0) return 0;
    return ((uint32_t)adc * config.pullupResistorOhms) / (1023 - adc);
}

int ohmsToAdc(uint32_t ohms) {
    return (int)((1023UL * ohms) / (config.pullupResistorOhms + ohms));
}

// --- Hardware Drivers ---

void mark(int time) {
    pinMode(PIN_REMOTE, OUTPUT);
    digitalWrite(PIN_REMOTE, LOW);
    delayMicroseconds(time);
}

void space(int time) {
    pinMode(PIN_REMOTE, INPUT);
    delayMicroseconds(time);
}

void sendKenwoodCommand(uint8_t command) {
    uint32_t data = 0;
    data |= ((uint32_t)KENWOOD_ADDR) << 0;
    data |= ((uint32_t)(~KENWOOD_ADDR & 0xFF)) << 8;
    data |= ((uint32_t)command) << 16;
    data |= ((uint32_t)(~command & 0xFF)) << 24;

    mark(9000);
    space(4500);
    for (int i = 0; i < 32; i++) {
        if (data & (1UL << i)) {
            mark(560); space(1690);
        } else {
            mark(560); space(560);
        }
    }
    mark(560);
    space(0);
}

void sendKenwoodRepeat() {
    mark(9000);
    space(2250);
    mark(560);
    space(0);
}

void setDigipot(uint32_t targetOhms) {
    int wiper = 0;
    if (targetOhms > config.digipotWiperOhms) {
        wiper = ((targetOhms - config.digipotWiperOhms) * 256UL) / config.digipotMaxOhms;
    }
    if (wiper > 255) wiper = 255;
    if (wiper < 0) wiper = 0;
    
    digitalWrite(PIN_DIGIPOT_CS, LOW);
    SPI.transfer(0x00);
    SPI.transfer(wiper & 0xFF);
    digitalWrite(PIN_DIGIPOT_CS, HIGH);
}

void releaseDigipot() {
    digitalWrite(PIN_DIGIPOT_CS, LOW);
    SPI.transfer(0x00);
    SPI.transfer(255); // Max resistance (Open)
    digitalWrite(PIN_DIGIPOT_CS, HIGH);
}

// --- Output Abstraction ---

void sendFullCommand(uint32_t payload) {
    if (config.outputMode == MODE_KENWOOD_NEC) {
        sendKenwoodCommand((uint8_t)payload);
    } else if (config.outputMode == MODE_PIONEER_DIGIPOT) {
        setDigipot(payload);
        delay(60); // Hold for 60ms so radio reads it
    }
}

void sendRepeatCommand(uint32_t payload) {
    if (config.outputMode == MODE_KENWOOD_NEC) {
        sendKenwoodRepeat();
    } else if (config.outputMode == MODE_PIONEER_DIGIPOT) {
        // For Pioneer, a "repeat pulse" for a rotary encoder MUST be a distinct press.
        releaseDigipot();
        delay(20);
        setDigipot(payload);
        delay(60);
    }
}

void releaseOutput() {
    if (config.outputMode == MODE_PIONEER_DIGIPOT) {
        releaseDigipot();
    }
}

// --- Core Logic ---

void triggerOutput(uint32_t payload, bool repeatable, bool isPhysicalHold, const String& sourceName) {
    unsigned long now = millis();
    
    if (config.verbosity >= 1 && (!outputIsActive || currentRepeatPayload != payload)) {
        Serial.print("["); Serial.print(sourceName); Serial.print("] Action -> ");
        if (config.outputMode == MODE_KENWOOD_NEC) {
            Serial.print("NEC 0x"); Serial.println(payload, HEX);
        } else {
            Serial.print("Pioneer "); Serial.print(payload); Serial.println(" Ohms");
        }
    }
    
    if (testMode) {
        if (!outputIsActive || currentRepeatPayload != payload) {
            outputIsActive = true;
            currentRepeatPayload = payload;
            lastRepeatTime = now;
            lastCommandWasFull = true;
        } else if (repeatable && isPhysicalHold && (now - lastRepeatTime >= 108)) {
            if (config.verbosity >= 2) Serial.println("TEST -> (REPEAT)");
            lastRepeatTime = now;
            lastCommandWasFull = false;
        }
        return;
    }
    
    TXLED1; RXLED1;
    
    if (!outputIsActive || currentRepeatPayload != payload) {
        while (millis() - lastRepeatTime < 110) delay(1);
        lastRepeatTime = millis();
        sendFullCommand(payload);
        outputIsActive = true;
        currentRepeatPayload = payload;
        lastCommandWasFull = true;
    } else if (repeatable && isPhysicalHold) {
        unsigned long requiredGap = lastCommandWasFull ? 108 : 108;
        if (now - lastRepeatTime >= requiredGap) {
            lastRepeatTime = millis();
            if (config.outputMode == MODE_KENWOOD_NEC) {
                sendKenwoodRepeat(); // physical hold NEC just uses repeat codes
            } else {
                // physical hold Digipot: do nothing! The resistance stays locked by hardware.
            }
            lastCommandWasFull = false;
        }
    }
    
    TXLED0; RXLED0;
}

// --- Configuration ---

void loadPreset(String car, String radio) {
    for (int i=0; i<8; i++) config.analog[i].active = false;
    
    if (car == "gm") {
        config.pullupResistorOhms = 2700;
        config.digipotMaxOhms = 100000;
        config.digipotWiperOhms = 75;
        
        struct GMButton { int id; uint16_t ohms; uint16_t tol; bool rep; uint32_t kenwood; uint32_t pioneer; };
        GMButton gm[] = {
            {0, 1400,  150,  true,  0x14, 16000}, // Vol Up
            {1, 1770,  200,  true,  0x15, 24000}, // Vol Down
            {4, 2190,  200,  false, 0x0E, 8000},  // Play/Pause
            {7, 2740,  250,  false, 0x16, 3500},  // Mute
            {3, 3580,  300,  true,  0x0A, 11000}, // Prev
            {2, 5000,  400,  true,  0x0B, 8000},  // Next
            {5, 7800,  600,  false, 0x13, 1200},  // Source
            {6, 16500, 1500, false, 0x0C, 1200}   // Preset
        };
        
        for (int i=0; i<8; i++) {
            config.analog[gm[i].id].active = true;
            config.analog[gm[i].id].minADC = ohmsToAdc(gm[i].ohms - gm[i].tol);
            config.analog[gm[i].id].maxADC = ohmsToAdc(gm[i].ohms + gm[i].tol);
            config.analog[gm[i].id].action.repeatable = gm[i].rep;
            
            if (radio == "kenwood") config.analog[gm[i].id].action.payload = gm[i].kenwood;
            else if (radio == "pioneer") config.analog[gm[i].id].action.payload = gm[i].pioneer;
        }
        
        config.rotary[0].action.repeatable = true;
        config.rotary[1].action.repeatable = true;
        config.rotary[2].action.repeatable = false;
        
        if (radio == "kenwood") {
            config.outputMode = MODE_KENWOOD_NEC;
            config.rotary[0].action.payload = 0x14;
            config.rotary[1].action.payload = 0x15;
            config.rotary[2].action.payload = 0x16;
        } else if (radio == "pioneer") {
            config.outputMode = MODE_PIONEER_DIGIPOT;
            config.rotary[0].action.payload = 16000;
            config.rotary[1].action.payload = 24000;
            config.rotary[2].action.payload = 3500;
        }
    }
    
    config.verbosity = 1;
    config.magic_byte = EEPROM_MAGIC;
    EEPROM.put(EEPROM_OFFSET, config);
    Serial.println("Preset loaded and saved! Output Mode: " + radio);
}

void loadConfig() {
    EEPROM.get(EEPROM_OFFSET, config);
    if (config.magic_byte != EEPROM_MAGIC) {
        Serial.println("First run detected. Initializing GM/Kenwood preset...");
        loadPreset("gm", "kenwood");
    }
}

void printConfig() {
    Serial.println("--- Current Configuration ---");
    Serial.print("Output Mode: "); Serial.println(config.outputMode == MODE_KENWOOD_NEC ? "Kenwood (NEC)" : "Pioneer/Sony (Digipot)");
    Serial.print("Verbosity: "); Serial.println(config.verbosity);
    Serial.print("Pullup Resistor: "); Serial.print(config.pullupResistorOhms); Serial.println(" Ohms");
    Serial.print("Digipot Max: "); Serial.print(config.digipotMaxOhms); Serial.println(" Ohms");
    
    for (int i=0; i<8; i++) {
        if (!config.analog[i].active) continue;
        uint32_t minOhms = adcToOhms(config.analog[i].minADC);
        uint32_t maxOhms = adcToOhms(config.analog[i].maxADC);
        uint32_t targetOhms = (minOhms + maxOhms) / 2;
        
        Serial.print("Analog "); Serial.print(i);
        Serial.print(": ~"); Serial.print(targetOhms); Serial.print(" Ohms (");
        Serial.print(minOhms); Serial.print("-"); Serial.print(maxOhms);
        Serial.print(") ADC["); Serial.print(config.analog[i].minADC); Serial.print("-"); Serial.print(config.analog[i].maxADC);
        Serial.print("] Payload="); 
        if (config.outputMode == MODE_KENWOOD_NEC) { Serial.print("0x"); Serial.print(config.analog[i].action.payload, HEX); }
        else Serial.print(config.analog[i].action.payload);
        Serial.print(" Rep="); Serial.println(config.analog[i].action.repeatable ? "Yes" : "No");
    }
    const char* rotNames[] = {"CW", "CCW", "BTN"};
    for (int i=0; i<3; i++) {
        Serial.print("Rotary "); Serial.print(rotNames[i]);
        Serial.print(": Payload="); 
        if (config.outputMode == MODE_KENWOOD_NEC) { Serial.print("0x"); Serial.print(config.rotary[i].action.payload, HEX); }
        else Serial.print(config.rotary[i].action.payload);
        Serial.print(" Rep="); Serial.println(config.rotary[i].action.repeatable ? "Yes" : "No");
    }
}

void handleSerialUI() {
    if (Serial.available()) {
        String cmd = Serial.readStringUntil('\n');
        cmd.trim();
        if (cmd == "help") {
            Serial.println("Commands:");
            Serial.println("  show       - Show current config");
            Serial.println("  read       - Print ADC and Ohms values for 5 seconds");
            Serial.println("  test       - Toggle Test Mode");
            Serial.println("  preset <car> <radio> - Load a preset (e.g., 'preset gm kenwood' or 'preset gm pioneer')");
            Serial.println("  set a_ohms <id> <target_ohms> <tol_ohms> <payload> <rep> - Set analog config using Ohms");
            Serial.println("  set a_adc <id> <minADC> <maxADC> <payload> <rep> - Set analog config using ADC directly");
            Serial.println("  set r <id> <payload> <rep> - Set rotary config (id 0=CW, 1=CCW, 2=BTN)");
            Serial.println("  set pullup <ohms> - Set hardware pull-up resistor value");
            Serial.println("  set v <0-2> - Set verbosity (0=Quiet, 1=Actions, 2=Debug)");
            Serial.println("  save       - Save config to EEPROM");
        } else if (cmd == "show") {
            printConfig();
        } else if (cmd == "read") {
            Serial.println("Reading ADC for 5 seconds...");
            unsigned long start = millis();
            while (millis() - start < 5000) {
                int adc = analogRead(PIN_ANALOG);
                Serial.print("ADC: "); Serial.print(adc);
                Serial.print(" -> "); Serial.print(adcToOhms(adc)); Serial.println(" Ohms");
                delay(100);
            }
            Serial.println("Done.");
        } else if (cmd == "test") {
            testMode = !testMode;
            Serial.print("Test Mode is now: "); Serial.println(testMode ? "ON" : "OFF");
        } else if (cmd.startsWith("set v ")) {
            config.verbosity = cmd.substring(6).toInt();
            Serial.println("Verbosity updated.");
        } else if (cmd.startsWith("set pullup ")) {
            config.pullupResistorOhms = cmd.substring(11).toInt();
            Serial.println("Pullup updated.");
        } else if (cmd.startsWith("preset ")) {
            int spaceIndex = cmd.indexOf(' ', 7);
            if (spaceIndex != -1) {
                String car = cmd.substring(7, spaceIndex);
                String radio = cmd.substring(spaceIndex + 1);
                loadPreset(car, radio);
            } else {
                Serial.println("Usage: preset <car> <radio>");
            }
        } else if (cmd.startsWith("set a_ohms ")) {
            int id, targetO, tolO, rep;
            char payloadStr[16];
            if (sscanf(cmd.c_str(), "set a_ohms %d %d %d %15s %d", &id, &targetO, &tolO, payloadStr, &rep) == 5) {
                if (id >= 0 && id < 8) {
                    config.analog[id].active = true;
                    config.analog[id].minADC = ohmsToAdc(targetO - tolO);
                    config.analog[id].maxADC = ohmsToAdc(targetO + tolO);
                    config.analog[id].action.payload = strtoul(payloadStr, NULL, 0);
                    config.analog[id].action.repeatable = (rep > 0);
                    Serial.println("Analog Ohms config updated.");
                }
            }
        } else if (cmd.startsWith("set a_adc ")) {
            int id, minA, maxA, rep;
            char payloadStr[16];
            if (sscanf(cmd.c_str(), "set a_adc %d %d %d %15s %d", &id, &minA, &maxA, payloadStr, &rep) == 5) {
                if (id >= 0 && id < 8) {
                    config.analog[id].active = true;
                    config.analog[id].minADC = minA;
                    config.analog[id].maxADC = maxA;
                    config.analog[id].action.payload = strtoul(payloadStr, NULL, 0);
                    config.analog[id].action.repeatable = (rep > 0);
                    Serial.println("Analog ADC config updated.");
                }
            }
        } else if (cmd.startsWith("set r ")) {
            int id, rep;
            char payloadStr[16];
            if (sscanf(cmd.c_str(), "set r %d %15s %d", &id, payloadStr, &rep) == 3) {
                if (id >= 0 && id < 3) {
                    config.rotary[id].action.payload = strtoul(payloadStr, NULL, 0);
                    config.rotary[id].action.repeatable = (rep > 0);
                    Serial.println("Rotary config updated.");
                }
            }
        } else if (cmd == "save") {
            EEPROM.put(EEPROM_OFFSET, config);
            Serial.println("Config saved to EEPROM.");
        } else if (cmd.length() > 0) {
            Serial.println("Unknown command. Type 'help'.");
        }
    }
}

void handleAnalog() {
    int adc = analogRead(PIN_ANALOG);
    int currentMatch = -1;
    
    for (int i=0; i<8; i++) {
        if (config.analog[i].active && adc >= config.analog[i].minADC && adc <= config.analog[i].maxADC) {
            currentMatch = i;
            break;
        }
    }
    
    if (currentMatch != lastAnalogMatch) lastAnalogDebounceTime = millis();
    
    if ((millis() - lastAnalogDebounceTime) > 50) {
        if (currentMatch != debouncedAnalogMatch) {
            debouncedAnalogMatch = currentMatch;
            if (debouncedAnalogMatch != -1) {
                triggerOutput(config.analog[debouncedAnalogMatch].action.payload, 
                              config.analog[debouncedAnalogMatch].action.repeatable, true, 
                              "Analog " + String(debouncedAnalogMatch));
            } else {
                if (outputIsActive) {
                    outputIsActive = false;
                    releaseOutput();
                    if (config.verbosity >= 2) Serial.println("[System] Released");
                }
            }
        } else if (debouncedAnalogMatch != -1) {
            if (config.analog[debouncedAnalogMatch].action.repeatable) {
                triggerOutput(config.analog[debouncedAnalogMatch].action.payload, true, true, 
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
    if (btnState != lastEncoderBtnState) encoderBtnDebounceTime = millis();
    
    if ((millis() - encoderBtnDebounceTime) > 50) {
        if (btnState != debouncedEncoderBtnState) {
            debouncedEncoderBtnState = btnState;
            if (debouncedEncoderBtnState == LOW) {
                triggerOutput(config.rotary[2].action.payload, config.rotary[2].action.repeatable, true, "Rotary BTN");
            } else {
                if (debouncedAnalogMatch == -1 && pendingRotaryPulses == 0) {
                    outputIsActive = false;
                    releaseOutput();
                }
            }
        } else if (debouncedEncoderBtnState == LOW) {
            if (config.rotary[2].action.repeatable) {
                triggerOutput(config.rotary[2].action.payload, true, true, "Rotary BTN");
            }
        }
    }
    lastEncoderBtnState = btnState;
}

void setup() {
    Serial.begin(115200);
    
    pinMode(PIN_REMOTE, INPUT);
    pinMode(PIN_DIGIPOT_CS, OUTPUT);
    digitalWrite(PIN_DIGIPOT_CS, HIGH); // Disable digipot initially
    
    SPI.begin();
    
    oldPosition = myEnc.read();
    pinMode(PIN_ENCODER_BTN, INPUT_PULLUP);
    pinMode(PIN_ANALOG, INPUT_PULLUP);
    
    loadConfig();
    
    TXLED0; RXLED0;
    
    delay(2000);
    Serial.println("Universal Steering Wheel Bridge V2 initialized.");
}

void loop() {
    handleAnalog();
    handleRotary();
    handleSerialUI();
    
    if (pendingRotaryPulses != 0 && debouncedAnalogMatch == -1 && debouncedEncoderBtnState == HIGH) {
        unsigned long now = millis();
        uint32_t payload = (pendingRotaryPulses > 0) ? config.rotary[0].action.payload : config.rotary[1].action.payload;
        bool repeatable = (pendingRotaryPulses > 0) ? config.rotary[0].action.repeatable : config.rotary[1].action.repeatable;
        String dirName = (pendingRotaryPulses > 0) ? "Rotary CW" : "Rotary CCW";

        if (!outputIsActive || currentRepeatPayload != payload || (now - lastRepeatTime > 150)) {
            if (now - lastRepeatTime >= 110) {
                lastRepeatTime = millis();
                
                if (config.verbosity >= 1) {
                    Serial.print("["); Serial.print(dirName); Serial.print("] Action -> ");
                    if (config.outputMode == MODE_KENWOOD_NEC) { Serial.print("NEC 0x"); Serial.println(payload, HEX); }
                    else { Serial.print("Pioneer "); Serial.print(payload); Serial.println(" Ohms"); }
                }
                
                if (!testMode) sendFullCommand(payload);
                
                outputIsActive = true;
                currentRepeatPayload = payload;
                lastCommandWasFull = true;
                
                if (pendingRotaryPulses > 0) pendingRotaryPulses--;
                else pendingRotaryPulses++;
            }
        } else {
            if (repeatable) {
                unsigned long requiredGap = 108; // Default for NEC
                if (config.outputMode == MODE_PIONEER_DIGIPOT) {
                    requiredGap = lastCommandWasFull ? 108 : 40;
                }
                if (now - lastRepeatTime >= requiredGap) {
                    lastRepeatTime = millis();
                    if (!testMode) sendRepeatCommand(payload);
                    lastCommandWasFull = false;
                    
                    if (pendingRotaryPulses > 0) pendingRotaryPulses--;
                    else pendingRotaryPulses++;
                }
            } else {
                if (now - lastRepeatTime >= 110) {
                    lastRepeatTime = millis();
                    if (!testMode) sendFullCommand(payload);
                    lastCommandWasFull = true;
                    
                    if (pendingRotaryPulses > 0) pendingRotaryPulses--;
                    else pendingRotaryPulses++;
                }
            }
        }
        
        if (pendingRotaryPulses == 0) {
            outputIsActive = false;
            releaseOutput();
        }
    }
}
