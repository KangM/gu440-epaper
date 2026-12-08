SDCC ?= sdcc
SDAS8051 ?= sdas8051
PACKIHX ?= packihx
PYTHON ?= python3

SOURCES := main.c dispatch.c hardware.c image_store.c panel.c radio.c spi_flash.c
CFLAGS := -mmcs51 --model-large --std-c11 --opt-code-speed \
          --code-loc 0x0800 --code-size 0x57f0 --xram-loc 0xf600 --xram-size 0x0900
ifeq ($(NFC),1)
BUILD := build-nfc
CFLAGS += -DIMAGE_ENABLE_NFC
NFC_OBJECT = $(BUILD)/nfc_transport.rel
else
BUILD := build
endif
ifeq ($(TEST),1)
BUILD := $(BUILD)-selftest
CFLAGS += -DPANEL_SELFTEST
endif
ifeq ($(RF_CAPTURE),1)
BUILD := $(BUILD)-capture
CFLAGS += -DIMAGE_RF_CAPTURE
endif
ifeq ($(LOWPOWER),1)
SLEEP_MS ?= 5000
BUILD := $(BUILD)-lowpower-$(SLEEP_MS)ms
SOURCES += lowpower.c
CFLAGS += -DIMAGE_LOWPOWER -DIMAGE_SLEEP_MS=$(SLEEP_MS)
CFLAGS := $(subst --xram-size 0x0900,--xram-size 0x07a2,$(CFLAGS))
# 指示灯的代码要塞进已经写满的 0x57f0，只能让链接器优先压体积。
CFLAGS := $(subst --opt-code-speed,--opt-code-size,$(CFLAGS))
ifeq ($(FD_WAKE),1)
BUILD := $(BUILD)-fd
CFLAGS += -DIMAGE_FD_WAKE
endif
endif
ifeq ($(OTA),1)
BUILD := $(BUILD)-ota
SOURCES += ota.c ota_auth.c
CFLAGS += -DIMAGE_ENABLE_OTA
CFLAGS := $(subst --opt-code-speed,--opt-code-size,$(CFLAGS))
OTA_BOOT = $(BUILD)/ota_boot.ihx
OTA_BOOT_FLAGS := -mmcs51 --model-small --std-c11 --opt-code-size \
                  --code-loc 0x00a4 --code-size 0x074c
endif
# 白光与呼吸指示只在带 NFC 的低功耗构建里启用：OTA 变体的应用区已经贴着
# 0x5FF0 的触发字节，没有容纳额外代码的空间。
ifeq ($(NFC),1)
ifeq ($(LOWPOWER),1)
ifneq ($(OTA),1)
SOURCES += led.c settings.c
CFLAGS += -DIMAGE_ENABLE_LED
endif
endif
endif
# 电流底噪探针：只有时钟和 PM2，不链任何业务模块。覆盖上面所有配置。
ifeq ($(MINIMAL),1)
BUILD := build-minimal
SOURCES := minimal.c hardware.c lowpower.c
CFLAGS := -mmcs51 --model-large --std-c11 --opt-code-size \
          --code-loc 0x0800 --code-size 0x57f0 --xram-loc 0xf600 --xram-size 0x07a2 \
          -DIMAGE_LOWPOWER -DIMAGE_SLEEP_MS=$(if $(SLEEP_MS),$(SLEEP_MS),5000)
endif

OBJECTS := $(SOURCES:%.c=$(BUILD)/%.rel) $(BUILD)/boot_vectors.rel \
           $(BUILD)/flash_trigger.rel $(NFC_OBJECT)

all: $(BUILD)/receiver.hex

$(BUILD):
	mkdir -p $@

$(BUILD)/%.rel: %.c $(wildcard *.h) ../image_protocol.h | $(BUILD)
	$(SDCC) $(CFLAGS) -c $< -o $@

$(BUILD)/nfc_transport.rel: ../nfc/nfc_transport.c ../nfc/nfc_transport.h hardware.h ../image_protocol.h | $(BUILD)
	$(SDCC) $(CFLAGS) -I. -c $< -o $@

$(BUILD)/%.rel: %.asm | $(BUILD)
	$(SDAS8051) -plosgff -o $@ $<

$(BUILD)/receiver.ihx: $(OBJECTS)
	$(SDCC) $(CFLAGS) $(OBJECTS) -o $@

ifeq ($(OTA),1)
$(BUILD)/ota_boot.rel: ota_boot.c ota_storage.h | $(BUILD)
	$(SDCC) $(OTA_BOOT_FLAGS) -c $< -o $@

$(BUILD)/ota_boot.ihx: $(BUILD)/ota_boot_entry.rel $(BUILD)/ota_boot.rel
	$(SDCC) $(OTA_BOOT_FLAGS) $^ -o $@

$(BUILD)/receiver.hex: $(BUILD)/receiver.ihx $(OTA_BOOT) verify_hex.py
	$(PYTHON) verify_hex.py $< --boot $(OTA_BOOT) --output $@
else
$(BUILD)/receiver.hex: $(BUILD)/receiver.ihx verify_hex.py
	$(PACKIHX) $< > $@
	$(PYTHON) verify_hex.py $@
endif

.PHONY: all
