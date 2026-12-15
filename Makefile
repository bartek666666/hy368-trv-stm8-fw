# Makefile — FW głowicy TRV (STM8L052C6, SDCC)
#   make             -> build/trvfw.ihx (bootloader 0x8000 + aplikacja 0x9000, do SWIM) + build/trvfw.ota.json (OTA)
#   make standalone  -> build/trvfw-standalone.ihx (bez bootloadera, od 0x8000; OTA tylko na sucho) + .ota.json
MCU      := stm8
SDCC     := sdcc
PY       := python3
CFLAGS   := -m$(MCU) --std-c99 --opt-code-size -Isrc -Icommon
BUILD    := build
HDR      := $(wildcard src/*.h common/*.h)

APP_SRC  := $(wildcard src/*.c)
APP_REL  := $(patsubst src/%.c,$(BUILD)/app/%.rel,$(APP_SRC))
SA_REL   := $(patsubst src/%.c,$(BUILD)/sa/%.rel,$(APP_SRC)) $(BUILD)/sa/ota_xfer.rel
BOOT_REL := $(patsubst boot/%.c,$(BUILD)/boot/%.rel,$(wildcard boot/*.c)) $(BUILD)/boot/ota_xfer.rel

.PHONY: all standalone size clean
all: $(BUILD)/trvfw.ihx $(BUILD)/trvfw.ota.json size

standalone: $(BUILD)/trvfw-standalone.ihx $(BUILD)/trvfw-standalone.ota.json

$(BUILD)/app/%.rel: src/%.c $(HDR) | $(BUILD)/app
	$(SDCC) $(CFLAGS) -c $< -o $@
$(BUILD)/sa/%.rel: src/%.c $(HDR) | $(BUILD)/sa
	$(SDCC) $(CFLAGS) -DOTA_DRY_RUN -c $< -o $@
$(BUILD)/sa/ota_xfer.rel: common/ota_xfer.c $(HDR) | $(BUILD)/sa
	$(SDCC) $(CFLAGS) -c $< -o $@
$(BUILD)/boot/%.rel: boot/%.c $(HDR) | $(BUILD)/boot
	$(SDCC) $(CFLAGS) -c $< -o $@
$(BUILD)/boot/ota_xfer.rel: common/ota_xfer.c $(HDR) | $(BUILD)/boot
	$(SDCC) $(CFLAGS) -c $< -o $@

# main.rel pierwszy: SDCC bierze tablicę wektorów z pliku z main()
$(BUILD)/app/trvfw-app.ihx: $(APP_REL)
	$(SDCC) $(CFLAGS) --code-loc 0x9000 $(BUILD)/app/main.rel $(filter-out $(BUILD)/app/main.rel,$^) -o $@
$(BUILD)/boot/boot.ihx: $(BOOT_REL)
	$(SDCC) $(CFLAGS) --code-loc 0x8000 $(BUILD)/boot/boot.rel $(filter-out $(BUILD)/boot/boot.rel,$^) -o $@
$(BUILD)/trvfw-standalone.ihx: $(SA_REL)
	$(SDCC) $(CFLAGS) $(BUILD)/sa/main.rel $(filter-out $(BUILD)/sa/main.rel,$^) -o $@

$(BUILD)/trvfw.ihx: $(BUILD)/boot/boot.ihx $(BUILD)/app/trvfw-app.ihx tools/mkfull.py
	$(PY) tools/mkfull.py $(BUILD)/boot/boot.ihx $(BUILD)/app/trvfw-app.ihx -o $@
$(BUILD)/trvfw.ota.json: $(BUILD)/app/trvfw-app.ihx tools/mkota.py
	$(PY) tools/mkota.py $< --base 0x9000 -o $@
$(BUILD)/trvfw-standalone.ota.json: $(BUILD)/trvfw-standalone.ihx tools/mkota.py
	$(PY) tools/mkota.py $< -o $@

$(BUILD)/app $(BUILD)/sa $(BUILD)/boot:
	mkdir -p $@

# Podsumowanie zajętości z plików .map
size: $(BUILD)/trvfw.ihx
	@echo "================ ZAJĘTOŚĆ (STM8L052C6: 32768 B Flash / 2048 B RAM / 256 B EEPROM) ================"
	@for m in $(BUILD)/boot/boot.map $(BUILD)/app/trvfw-app.map; do echo "--- $$m"; \
	  grep -E "^(HOME|CODE|CONST|INITIALIZER|DATA|INITIALIZED) " $$m | sort -u; done

clean:
	rm -rf $(BUILD)
