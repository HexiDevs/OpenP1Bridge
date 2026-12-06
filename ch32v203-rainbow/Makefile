APP_MAX ?= 0xC000
export APP_MAX

CH32FUN ?= $(CURDIR)/third_party/ch32fun/ch32fun
export CH32FUN

# Pinned so a fresh clone builds reproducibly.
CH32FUN_COMMIT := 544a62e98b32eb5095f62f7a3a2ebe6c2cacca34

.PHONY: all setup bootloader app factory flash flash-factory test clean

all: bootloader app factory

setup:
	@if [ ! -f "$(CH32FUN)/ch32fun.mk" ]; then \
		if [ "$(CH32FUN)" = "$(CURDIR)/third_party/ch32fun/ch32fun" ]; then \
			echo "Cloning ch32fun..."; \
			git clone https://github.com/cnlohr/ch32fun.git third_party/ch32fun; \
			git -C third_party/ch32fun checkout $(CH32FUN_COMMIT); \
		else \
			echo "error: CH32FUN=$(CH32FUN) is not a ch32fun checkout"; \
			exit 1; \
		fi; \
	fi

bootloader: setup
	$(MAKE) -C bootloader

app: setup
	$(MAKE) -C app

factory: bootloader app
	APP_MAX=$(APP_MAX) python3 tools/mkfactory.py

# Subsequent updates: no BOOT0, just USB-C.
flash: app
	python3 tools/flash.py app/app.bin

# Host-side protocol check; no hardware needed.
test: app
	python3 tools/selftest.py

# First flash only: needs BOOT0=1.
flash-factory: factory
	@echo "First flash (factory ROM bootloader):"
	@echo "  1. Set BOOT0=1, BOOT1=0"
	@echo "  2. Plug in USB-C"
	@echo "  3. wchisp flash factory.bin"
	@echo "  4. Set BOOT0=0, power-cycle"

clean:
	$(MAKE) -C bootloader clean
	$(MAKE) -C app clean
	rm -f factory.bin
