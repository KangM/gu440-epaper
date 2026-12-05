CROSS_COMPILE ?= arm-none-eabi-
CC := $(CROSS_COMPILE)gcc
OBJCOPY := $(CROSS_COMPILE)objcopy

CFLAGS := -mcpu=cortex-m0 -mthumb -std=c11 -Os -Wall -Wextra -Werror \
          -ffreestanding -fno-builtin -ffunction-sections -fdata-sections
LDFLAGS := -nostdlib -Wl,--gc-sections -T nrf51822.ld

all: sender.hex

sender.elf: sender.c nrf51822.ld
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ sender.c

sender.hex: sender.elf
	$(OBJCOPY) -O ihex $< $@

.PHONY: all
