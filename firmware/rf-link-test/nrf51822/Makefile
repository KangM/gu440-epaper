CROSS_COMPILE ?= arm-none-eabi-
CC := $(CROSS_COMPILE)gcc
OBJCOPY := $(CROSS_COMPILE)objcopy

CFLAGS := -mcpu=cortex-m0 -mthumb -std=c11 -Os -Wall -Wextra -Werror \
          -ffreestanding -fno-builtin -ffunction-sections -fdata-sections
LDFLAGS := -nostdlib -Wl,--gc-sections -T nrf51822.ld
# 同 ../image-update/nrf51822/Makefile: -nostdlib 去掉了 -lgcc，
# 但 GCC 14 的 __gnu_thumb1_case_* 辅助函数需要它。
LDLIBS := -lgcc

all: sender.hex

sender.elf: sender.c nrf51822.ld
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ sender.c $(LDLIBS)

sender.hex: sender.elf
	$(OBJCOPY) -O ihex $< $@

.PHONY: all
