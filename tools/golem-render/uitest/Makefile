# GOLEM 2 UI test: the real menu, buttons, presets, FatFs (RAM disk) and sound engine on the PC.
#   make -C tools/golem-render/uitest && cd tools/golem-render/uitest && ./uitest
# SPDX-License-Identifier: GPL-3.0-only
ROOT := ../../..
CORE := $(ROOT)/Core
SRCS := uitest.c stubs.c ramdisk.c lsdir.c \
	$(wildcard $(CORE)/Src/Soundengine/DSPAudio/*.c) \
	$(wildcard $(CORE)/Src/Soundengine/DSPAudio/FX/*.c) \
	$(wildcard $(CORE)/Src/Soundengine/DSPAudio/FX/VerbTools/*.c) \
	$(CORE)/Src/Soundengine/FxBus.c $(CORE)/Src/Soundengine/GolemParams.c $(CORE)/Src/Soundengine/GolemClock.c \
	$(CORE)/Src/Soundengine/ModMatrix_Processor.c $(CORE)/Src/Soundengine/Soundengine.c \
	$(CORE)/Src/Soundengine/MIDI/MidiParser.c $(CORE)/Src/Soundengine/MIDI/CortexParser.c \
	$(CORE)/Src/Soundengine/MIDI/ParameterArray.c $(CORE)/Src/Soundengine/MIDI/MidiVoiceControl.c \
	$(CORE)/Src/Parameters.c $(CORE)/Src/menu/Cc2Text.c $(CORE)/Src/menu/menu.c \
	$(CORE)/Src/menu/screensaver.c $(CORE)/Src/menu/golemScreen.c $(CORE)/Src/Preset/presetManager.c $(CORE)/Src/Preset/initKit.c \
	$(CORE)/Src/buttonHandler.c $(CORE)/Src/frontPanelParser.c \
	$(ROOT)/Middlewares/Third_Party/FatFs/src/ff.c
CFLAGS := -O1 -g -std=gnu11 -w -DUSER_SAMPLES_FLASH_EMULATION -Ihal -I../hal -I$(CORE)/Inc -I$(ROOT)/Middlewares/Third_Party/FatFs/src

uitest: $(SRCS) hal/ffconf.h hal/stm32f7xx_hal.h ../hal/stm32f7xx_hal.h stubs.c
	$(CC) $(CFLAGS) $(SRCS) -lm -o $@

# the firmware's FatFs settings without its hardware includes
hal/ffconf.h: $(ROOT)/FATFS/Target/ffconf.h
	sed -e '/#include "main.h"/d' -e '/#include "stm32f7xx_hal.h"/d' -e '/#include "bsp_driver_sd.h"/d' $< > $@

clean:
	rm -f uitest hal/ffconf.h
.PHONY: clean
