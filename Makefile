export DEVKITPRO ?= /opt/devkitpro
export DEVKITARM ?= $(DEVKITPRO)/devkitARM
export PATH := $(DEVKITARM)/bin:$(DEVKITPRO)/tools/bin:$(PATH)

ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft
CFLAGS := -std=gnu11 -O2 -Wall -Wextra -Werror -ffunction-sections -fdata-sections $(ARCH) -D__3DS__ -I$(DEVKITPRO)/libctru/include
SPECS := 3dsx.specs

.PHONY: all clean assets screenshots-host
all: 3DS-HW-Tester.cia 3DS-HW-Tester.3dsx

assets:
	python3 generate_assets.py

source/fonts.h icon.png banner.png audio.wav: generate_assets.py
	python3 generate_assets.py

build/main.o: source/main.c source/graphics.h source/fonts.h
	mkdir -p build
	$(DEVKITARM)/bin/arm-none-eabi-gcc $(CFLAGS) -c source/main.c -o $@

build/tester.elf: build/main.o
	$(DEVKITARM)/bin/arm-none-eabi-g++ $(ARCH) -specs=$(SPECS) -Wl,--gc-sections -o $@ $< -L$(DEVKITPRO)/libctru/lib -lctru -lm

icon.icn: icon.png
	bannertool makesmdh -s "3DS HW Tester" -l "New 3DS controls, touchscreen, motion, display and audio diagnostics" -p "Lightshifter" -i icon.png -o icon.icn

banner.bnr: banner.png audio.wav
	bannertool makebanner -i banner.png -a audio.wav -o banner.bnr

3DS-HW-Tester.cia: build/tester.elf tester.rsf icon.icn banner.bnr
	makerom -f cia -o $@ -elf build/tester.elf -rsf tester.rsf -icon icon.icn -banner banner.bnr -target t

3DS-HW-Tester.3dsx: build/tester.elf icon.icn
	3dsxtool build/tester.elf $@ --smdh=icon.icn

screenshots-host: source/main.c source/graphics.h source/fonts.h host_render.c
	mkdir -p build
	gcc -std=gnu11 -O2 -Wall -Wextra -Werror -DHOST_PREVIEW host_render.c -lm -o build/screenshots-host
	./build/screenshots-host

clean:
	rm -rf build 3DS-HW-Tester.cia 3DS-HW-Tester.3dsx icon.icn banner.bnr
