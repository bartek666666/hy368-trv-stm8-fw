# Makefile — FW głowicy TRV (STM8L052C6, SDCC)
MCU      := stm8
SDCC     := sdcc
CFLAGS   := -m$(MCU) --std-c99 --opt-code-size -Isrc
BUILD    := build
SRC      := $(wildcard src/*.c)
REL      := $(patsubst src/%.c,$(BUILD)/%.rel,$(SRC))
TARGET   := $(BUILD)/trvfw

.PHONY: all size clean
all: $(TARGET).ihx size

$(BUILD)/%.rel: src/%.c | $(BUILD)
	$(SDCC) $(CFLAGS) -c $< -o $@

$(TARGET).ihx: $(REL)
	$(SDCC) $(CFLAGS) $(REL) -o $@

$(BUILD):
	mkdir -p $(BUILD)

# Podsumowanie zajętości Flash/RAM z pliku .mem
size: $(TARGET).ihx
	@echo "================ ZAJĘTOŚĆ (STM8L052C6: 32768 B Flash / 2048 B RAM / 256 B EEPROM) ================"
	@cat $(TARGET).mem 2>/dev/null | grep -Ei "flash|rom|ram|stack|code|data|allocation|bytes" || true

clean:
	rm -rf $(BUILD)
