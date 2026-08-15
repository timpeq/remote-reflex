# Makefile for Arduino CLI

FQBN := arduino:avr:micro
PORT := /dev/ttyACM0
SKETCH := remote-reflex.ino

.PHONY: all setup build upload clean monitor diagrams

all: build diagrams

diagrams:
	@echo "Generating diagrams..."
	mmdc -i wiring_diagram.mmd -o wiring_diagram.svg -b white -t default -p puppeteer-config.json

setup:
	@echo "Setting up Arduino CLI..."
	arduino-cli core update-index
	arduino-cli core install arduino:avr
	arduino-cli lib install "Encoder"

build:
	@echo "Compiling sketch..."
	arduino-cli compile --fqbn $(FQBN) $(SKETCH)

upload: build
	@echo "Uploading sketch..."
	arduino-cli upload -p $(PORT) --fqbn $(FQBN) $(SKETCH)

clean:
	@echo "Cleaning build artifacts..."
	rm -rf .arduino15 Arduino
	rm -rf build

monitor:
	@echo "Opening serial monitor..."
	arduino-cli monitor -p $(PORT) -c baudrate=115200
