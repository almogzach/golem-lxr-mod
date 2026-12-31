# Test of the user sample loader with a folder as SD card and emulated flash.
#   make -C tools/golem-render/sdtest && python3 tools/golem-render/sdtest/run_test.py
ROOT := ../../..
CFLAGS := -O1 -g -std=gnu11 -Wall -DUSER_SAMPLES_FLASH_EMULATION \
	-I. -I../hal -I$(ROOT)/Core/Inc
sdtest: sdtest.c $(ROOT)/Core/Src/Soundengine/DSPAudio/UserSamples.c
	$(CC) $(CFLAGS) -o $@ $^ -lm
clean:
	rm -f sdtest
