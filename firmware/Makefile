# Three programs for the ATmega32 at 16 MHz. `make` builds and shows the sizes, `make flash APP=counter` loads one.
MCU     := atmega32
CC      := avr-gcc
OBJCOPY := avr-objcopy
BUILD   ?= build
DEFS    ?=
APPS    := timer recorder counter
CFLAGS  := -mmcu=$(MCU) -DF_CPU=16000000UL -Os -std=gnu11 -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
           -fshort-enums -flto -g $(DEFS)
LDFLAGS := -mmcu=$(MCU) -Wl,--gc-sections
COMMON  := $(wildcard drivers/*.c) $(wildcard logic/*.c)
HEADERS := $(wildcard drivers/*.h) $(wildcard logic/*.h)

all: $(APPS:%=$(BUILD)/%.hex) size

$(BUILD)/%.elf: apps/%.c $(COMMON) $(HEADERS) Makefile
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(LDFLAGS) $< $(COMMON) -o $@

$(BUILD)/%.hex: $(BUILD)/%.elf
	$(OBJCOPY) -O ihex -R .eeprom $< $@

size: $(APPS:%=$(BUILD)/%.elf)
	@avr-size $^

flash: $(BUILD)/$(APP).hex
	avrdude -p m32 -c $(or $(PROGRAMMER),usbasp) $(if $(PORT),-P $(PORT)) -U flash:w:$<:i

clean:
	rm -rf $(BUILD)

.PHONY: all size flash clean
.SECONDARY:
