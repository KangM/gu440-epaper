SDCC ?= sdcc
PACKIHX ?= packihx
BUILD ?= build
FLAGS = -mmcs51 --model-small --opt-code-size

.PHONY: all
all: $(BUILD)/nfc-bench.hex

$(BUILD):
	mkdir -p $@

$(BUILD)/nfc_bench.rel: nfc_bench.c nfc_transport.h ../image_protocol.h ../cc2510/hardware.h | $(BUILD)
	$(SDCC) $(FLAGS) -c $< -o $@

$(BUILD)/nfc_transport.rel: nfc_transport.c nfc_transport.h ../image_protocol.h ../cc2510/hardware.h | $(BUILD)
	$(SDCC) $(FLAGS) -c $< -o $@

$(BUILD)/hardware.rel: ../cc2510/hardware.c ../cc2510/hardware.h | $(BUILD)
	$(SDCC) $(FLAGS) -c $< -o $@

$(BUILD)/nfc-bench.ihx: $(BUILD)/nfc_bench.rel $(BUILD)/nfc_transport.rel $(BUILD)/hardware.rel
	$(SDCC) $(FLAGS) --xram-loc 0xf200 --xram-size 0x0e00 $^ -o $@

$(BUILD)/nfc-bench.hex: $(BUILD)/nfc-bench.ihx
	$(PACKIHX) $< > $@
