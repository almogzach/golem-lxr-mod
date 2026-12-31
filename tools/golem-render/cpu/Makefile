# GOLEM 2 CPU load test: the sound engine built for the Cortex-M7, run in QEMU with -icount.
#   make run     (needs arm-none-eabi-gcc and qemu-system-arm from xPack on the PATH)
# SPDX-License-Identifier: GPL-3.0-only
ROOT := ../../..
CORE := $(ROOT)/Core
ENGINE_SRCS := $(wildcard $(CORE)/Src/Soundengine/DSPAudio/*.c) \
	$(wildcard $(CORE)/Src/Soundengine/DSPAudio/FX/*.c) \
	$(wildcard $(CORE)/Src/Soundengine/DSPAudio/FX/VerbTools/*.c) \
	$(CORE)/Src/Soundengine/FxBus.c $(CORE)/Src/Soundengine/GolemParams.c $(CORE)/Src/Soundengine/GolemClock.c \
	$(CORE)/Src/Soundengine/ModMatrix_Processor.c $(CORE)/Src/Soundengine/MIDI/MidiParser.c \
	$(CORE)/Src/Soundengine/MIDI/CortexParser.c $(CORE)/Src/Soundengine/MIDI/ParameterArray.c \
	$(CORE)/Src/Soundengine/MIDI/MidiVoiceControl.c $(CORE)/Src/Parameters.c $(CORE)/Src/menu/Cc2Text.c
SRCS := cpu.c startup.c ../stubs.c $(ENGINE_SRCS)
# same code generation as the firmware build (see CMakeLists.txt / cmake presets)
ARCH := -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard
CFLAGS := $(ARCH) -O3 -ffast-math -freciprocal-math -mfp16-format=ieee -fomit-frame-pointer -ffunction-sections -fdata-sections -std=gnu11 -DUSER_SAMPLES_HOST_BUILD \
	-Iarmhal -I$(ROOT)/Drivers/CMSIS/Include -I$(CORE)/Inc -w
cpu.elf: $(SRCS) link.ld kit.h armhal/stm32f7xx_hal.h
	arm-none-eabi-gcc $(CFLAGS) $(SRCS) -T link.ld --specs=rdimon.specs -Wl,--gc-sections -lm -o $@
run: cpu.elf
	qemu-system-arm -M mps2-an500 -nographic -semihosting -icount shift=0 -kernel cpu.elf
clean:
	rm -f cpu.elf
.PHONY: run clean
