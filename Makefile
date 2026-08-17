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
	@echo "Checking system capabilities..."
	@if [ -f /proc/sys/kernel/apparmor_restrict_unprivileged_userns ] && [ "$$(cat /proc/sys/kernel/apparmor_restrict_unprivileged_userns)" = "1" ]; then \
		echo "ERROR: Ubuntu restricts unprivileged user namespaces. This breaks 'bwrap' used by nix/arduino-cli."; \
		echo "Please run this command outside the nix shell:"; \
		echo "sudo sysctl -w kernel.apparmor_restrict_unprivileged_userns=0"; \
		exit 1; \
	fi
	@if [ -f /proc/sys/kernel/unprivileged_userns_clone ] && [ "$$(cat /proc/sys/kernel/unprivileged_userns_clone)" = "0" ]; then \
		echo "ERROR: Debian/older Ubuntu restricts unprivileged user namespaces. This breaks 'bwrap' used by nix/arduino-cli."; \
		echo "Please run this command outside the nix shell:"; \
		echo "sudo sysctl -w kernel.unprivileged_userns_clone=1"; \
		exit 1; \
	fi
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
