# GOLEM 2 desktop renderer: builds the LXR sound engine for the PC.
#   make            -> ./render
# SPDX-License-Identifier: GPL-3.0-only
ROOT := ../..
CORE := $(ROOT)/Core
ENGINE_SRCS := $(wildcard $(CORE)/Src/Soundengine/DSPAudio/*.c) \
	$(wildcard $(CORE)/Src/Soundengine/DSPAudio/FX/*.c) \
	$(wildcard $(CORE)/Src/Soundengine/DSPAudio/FX/VerbTools/*.c) \
	$(CORE)/Src/Soundengine/FxBus.c \
	$(CORE)/Src/Soundengine/GolemParams.c \
	$(CORE)/Src/Soundengine/GolemClock.c \
	$(CORE)/Src/Soundengine/ModMatrix_Processor.c \
	$(CORE)/Src/Soundengine/MIDI/MidiParser.c \
	$(CORE)/Src/Soundengine/MIDI/CortexParser.c \
	$(CORE)/Src/Soundengine/MIDI/ParameterArray.c \
	$(CORE)/Src/Soundengine/MIDI/MidiVoiceControl.c \
	$(CORE)/Src/Parameters.c \
	$(CORE)/Src/menu/Cc2Text.c
SRCS := render.c stubs.c $(ENGINE_SRCS)
CFLAGS ?= -O2
CFLAGS += -std=gnu11 -DUSER_SAMPLES_HOST_BUILD -Ihal -I$(CORE)/Inc -w

render: $(SRCS) $(wildcard hal/*.h) $(wildcard $(CORE)/Inc/*.h $(CORE)/Inc/*/*.h $(CORE)/Inc/*/*/*.h)
	$(CC) $(CFLAGS) $(SRCS) -lm -o $@

clean:
	rm -f render
.PHONY: clean
