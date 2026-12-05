CROSS_COMPILE ?= arm-none-eabi-
CC := $(CROSS_COMPILE)gcc
OBJCOPY := $(CROSS_COMPILE)objcopy
OUT ?= .

CFLAGS := -mcpu=cortex-m0 -mthumb -std=c11 -Os -Wall -Wextra -Werror \
          -ffreestanding -fno-builtin -ffunction-sections -fdata-sections
LDFLAGS := -nostdlib -Wl,--gc-sections -T nrf51822.ld

all: $(OUT)/sender.hex

$(OUT)/sender.elf: sender.c ../image_protocol.h nrf51822.ld
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ sender.c

$(OUT)/sender.hex: $(OUT)/sender.elf
	$(OBJCOPY) -O ihex $< $@

.PHONY: all
