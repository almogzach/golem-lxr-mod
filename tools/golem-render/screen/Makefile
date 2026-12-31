# GOLEM 2 screensaver preview: the real animation code (menu/golemScreen.c) and tempo clock
# (Soundengine/GolemClock.c) on the PC, fed with a simulated drum pattern.
#   make && ./preview golem > golem.raw     (frames of 100x16 pixels, one byte per pixel)
#   python3 gif.py                          (all scenes -> GIFs in ./out)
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
SRCS := preview.c ../stubs.c $(CORE)/Src/menu/golemScreen.c $(ENGINE_SRCS)
CFLAGS := -O2 -std=gnu11 -DUSER_SAMPLES_HOST_BUILD -DGOLEM_SCREEN_PREVIEW -I../hal -I$(CORE)/Inc -w

preview: $(SRCS) $(CORE)/Inc/menu/golemScreen.h
	$(CC) $(CFLAGS) $(SRCS) -lm -o $@
clean:
	rm -f preview
.PHONY: clean
