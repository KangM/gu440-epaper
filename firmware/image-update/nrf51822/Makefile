CROSS_COMPILE ?= arm-none-eabi-
CC := $(CROSS_COMPILE)gcc
OBJCOPY := $(CROSS_COMPILE)objcopy
OUT ?= .

CFLAGS := -mcpu=cortex-m0 -mthumb -std=c11 -Os -Wall -Wextra -Werror \
          -ffreestanding -fno-builtin -ffunction-sections -fdata-sections
LDFLAGS := -nostdlib -Wl,--gc-sections -T nrf51822.ld
# GCC 14 的 -Os 会为密集的常量比较生成 __gnu_thumb1_case_* 跳表辅助函数，
# 它由 libgcc 提供。 -nostdlib 同时去掉了默认的 -lgcc，所以显式补回。
LDLIBS := -lgcc

all: $(OUT)/sender.hex

$(OUT)/sender.elf: sender.c ../image_protocol.h nrf51822.ld
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ sender.c $(LDLIBS)

$(OUT)/sender.hex: $(OUT)/sender.elf
	$(OBJCOPY) -O ihex $< $@

.PHONY: all
