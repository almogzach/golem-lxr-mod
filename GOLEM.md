# Golem 2: custom firmware for the LXR Eurorack module

Golem 2 is unofficial, modified firmware for the Erica Synths LXR Eurorack drum module. It is
**not** official Erica Synths firmware and Erica Synths does not support it (see
[NOTICE.md](NOTICE.md)). The boot screen shows `GOLEM v2.0` / `LXR firmware mod`.

It starts again from the stock v1.51 firmware (not from Golem 1) and adds:

1. a separate open hi-hat voice with its own parameters (voice 7);
2. a hi-hat choke switch, and hat pitch that follows velocity;
3. an FX send on every voice, and the reverb switched on in the FX rack;
4. user samples from the SD card, with a folder per voice and start/length per voice;
5. a set of new, clean and acoustic sounding kits;
6. an animated screensaver that follows the beat, and CV5 as a clock input (tempo for the
   screensaver, LFO sync and delay times in note values);
7. a desktop renderer to hear kits and test the engine on a computer.

Golem 1 features (second FX bus, split hats with shared settings, randomizer, per-voice morph)
are not in Golem 2.

## Installing

1. Build (see [README.md](README.md)) or take `LXRE_V2_V2.0.img`.
2. Copy it to the top folder of the SD card, remove older `LXRE*.img` files, and update as usual.
3. Optional: copy the kits folder `kits/proj20` to the card as `/proj20` and load project 20.
4. Optional: put samples in `/SAMPLES` on the card (see below).

Your old kits keep working. When a kit without voice 7 data is loaded (stock kits, Golem 1
kits), the open hat gets a copy of the hat settings, choke is turned on and all FX sends are off,
so the kit sounds as before.

## 1. Open hi-hat on its own (voice 7)

Trigger input 7 plays the open hat, input 6 plays the closed hat. They used to share one voice,
with only the decay time different. The open hat is now a second, full hat voice.

Page 7 in the menu is the open hat. It has the same pages as the closed hat:

| Page | Parameters |
|---|---|
| osc | coarse, fine, wave, PWM |
| amp | attack, decay, slope |
| mod | velocity to volume on/off, velocity to pitch |
| fm | mod osc 1/2 frequency, gain, wave |
| smp | transient wave, volume, frequency, sample start, sample length |
| filter | frequency, resonance, type, drive |
| mix | volume, pan, sample rate, distortion, audio out, FX send, choke |

Things kept simple on purpose:

- Voice 7 has no LFO, and it is not a mod matrix, velocity or CV target. The 16 KB fast RAM
  (ITCM) of the chip is nearly full (12.9 of 16 KB), so voice 7 runs from normal flash, and
  the LFO/mod target tables were left as they are.
- CV pitch (1V/oct) for the hat tunes both hats together.
- The old "open decay" parameter on page 6 is no longer used; set the open hat decay on page 7.

## 2. Hi-hat choke

`HH Choke` (page 7, mix) is on by default. When it is on, a closed hat hit cuts a ringing open
hat, like a real hi-hat pedal. The cut is a fast fade of about 4 ms, so it does not click.
Turn it off to let both ring together.

### Hat pitch follows velocity

`VelPitch` on the mod page of both hats (pages 6 and 7). At 0 it is off. Turned up, softer hits
play lower, up to 12 semitones lower at the softest hit with the amount at 127; a hit at full
velocity always plays at the set pitch. Real hats do this too. The new kits use a small amount
(22, about 2 semitones at the softest hit).

## 3. FX send on every voice

The FX rack (FX page) works as before. Each voice now also has an `FX Send` amount (0-127) on its
mix page (slot 6 on pages 1-6, on page 7 next to choke).

- The send is post fader and post pan: it follows the voice's volume and pan.
- The voice stays on its own output. The send adds a copy of it to the FX input.
- Only the effect comes back from the send, not a second dry copy. The FX `amount` (dry/wet)
  sets how loud the effect return is.
- A send does nothing when FX type is `off`, or when that voice's audio out is already set to the
  FX bus (that voice is fully in the FX anyway).
- Send amounts are saved in the kit and can be morphed.

All new kits load with a warm delay on the FX page and every send at 0, so you can turn up a
send and hear it at once. Change the FX page to anything you like.

### Reverb

The stock firmware has a plate reverb that was switched off. It is on again as FX type `rev`,
with pre-delay, decay, tone and reflection controls. While the reverb is selected, the snare,
cymbal and hat filters switch to a cheaper version, as the stock code already did.

The reverb is the heaviest effect. Measured on an emulated Cortex-M7 (see `tools/golem-render/cpu`),
one audio block of the stock load (6 voices, no FX) takes about 31% of the block time; 7 voices
with all sends into the delay about 36%; with the reverb about 51%; and with every oscillator
playing a sample and the reverb about 57%. These are instruction counts, not cycles, so the
real margin is smaller, but there is room to spare. Still listen for crackles the first time.

The FX send and the FX output work with every effect and every FX output setting, including a
single jack: the effect then only uses that jack (the reverb used to write both sides).
The tube distortion no longer adds a DC offset to its output when it is quiet.

Saving FX sends per pattern is not possible: the Eurorack firmware has no pattern sequencer
(it plays from the trigger inputs), so there are no patterns to store them in. Sends are saved
per kit and can be morphed between kits.

## 4. User samples

### Loading

- Each voice has its own folder on the SD card: `/SAMPLES/1` (voice 1) to `/SAMPLES/7` (open hat).
  Files directly in `/SAMPLES` are shared: every voice can use them.
- Names must be 8.3 (for example `KICK01.WAV`); the file system has no long file names.
  Files and folders starting with `.` or `_` are skipped.
- Up to 64 files in total, sorted by name in each folder. Restart the module after changing the card.
- The start-up screen shows the result, for example `36/36 flash`: samples in memory / sample
  files found, and where they are kept. `RAM only` means the flash area could not be used (only
  the 3 s RAM pool), `flash err` means erasing or writing the flash failed. Those two stay on the
  screen a little longer.
- PCM 8, 16, 24 or 32 bit, or 32 bit float, mono or stereo (stereo is mixed to mono), any sample
  rate.
- Samples get about 9 seconds in total at 44.1 kHz (more at lower sample rates): about 5.9 s in
  the chip's unused flash and about 3 s in RAM. Samples are stored at full 16-bit quality.
  See "Sample storage" below.

### Sample storage

- Flash: the firmware now uses only the first 480 KB of the chip, so the last 512 KB (sectors 6
  and 7) hold samples. RAM: a 128k-frame pool (about 3 s).
- At start-up the firmware lists the card's sample files (names, sizes and dates). If the list
  matches what is in flash, the samples are used from flash at once, with nothing written.
  If anything changed, flash is erased and the files are copied again. The screen shows
  `Flash copy xx%` while this runs; this takes a few seconds and only happens after a change.
  So flash wear only grows when you change the samples (flash lasts at least 10,000 erases).
- Files are placed whole, first into flash, then into RAM when flash is full. The order is: the
  shared files, then the voice folders in turn (the first file of voices 1 to 7, then the second
  file of each, and so on), so no voice is left without sounds when space runs out. A file that
  fits in neither place whole is cut to the bigger space left; files after that are not loaded.
  Put the long sounds (open hats, crashes, rides) in so they fit whole.
- If the copy is interrupted (power off), the next start sees an incomplete copy and copies again.
- FAT stores file times in 2-second steps; a file replaced with the same size within 2 seconds
  of the old one would not be noticed. Normal use never hits this.
- The sample area is the last 512 KB of the chip's first megabyte. The firmware reads the chip's
  flash size and bank mode and picks the right sectors: 1 MB single bank (sectors 6-7), 1 MB dual
  bank (sectors 12-19), 2 MB single bank (6-7) or 2 MB dual bank (8-11). After erasing it checks
  that the whole area is blank before writing. If none of this works, the screen says `RAM only`
  or `flash err` and the RAM pool (about 3 s) is used.
- If a firmware update also erases the sample area, the next start simply copies the samples
  again. A firmware image larger than 480 KB would not fit; this one is about 195 KB.

### Selecting

- On a voice's oscillator page, turn the waveform past the normal ones. Samples show as `s01`,
  `s02` and so on: that voice's own folder first, then the shared files. In edit mode the file
  name is shown.
- The choice is saved in the kit by its position in the list, not by name. If you add, remove or
  rename files later, a kit can pick up a different sample. Keep a fixed set of files per folder
  for kits you care about.
- The list always holds every file on the card, even one that did not fit in memory, so the
  numbers never shift and the waveform knob always reaches every sample. A sample that is not in
  memory shows `!` after its name and stays silent.

### Playing

- Coarse tune `0` plays the sample at its original pitch. Fine tune, pitch envelope and CV pitch
  work as usual. A sample restarts on every hit and plays once.
- `SmpStart` and `SmpLen` on the voice's `smp` page set where playback starts (0 = beginning) and
  how much of the rest plays (127 = up to the end). The last 2 ms fade out, so a shortened sample
  does not click. They apply to every oscillator of that voice that plays a sample.
- FM is not applied to samples.
- Samples are picked only with the oscillator page's wave. The wave on the `fm` page (the modulator)
  offers the 6 built-in shapes only. A kit saved earlier with a sample there still plays it.

## 5. New kits: "ORGANIC" (project 20)

Eight kits made for this firmware, all built with no drive, no distortion and no sample-rate
reduction. Every kit has the same layout:

| Voice | Sound |
|---|---|
| 1 | kick: sine body with a short pitch drop, a beater/click transient and a gentle low pass |
| 2 | tom, conga or a clean FM bell (depends on the kit) |
| 3 | second snare, tuned higher than voice 4, or a rim click |
| 4 | snare (tone plus band-passed noise and a real snare transient), or a hand clap |
| 5 | crash, ride or splash |
| 6 | closed hat |
| 7 | open hat (choke on) |

| Slot | Kit | Character |
|---|---|---|
| 0 | STUDIO | Studio acoustic kit: round kick, floor tom, high snare, big snare, crash |
| 1 | JAZZ | Tuned-up felt kick, ride with bell, brushy snare, tight high snare |
| 2 | HOUSE | Warm round kick, wood-like bell, rim snare, clap, ride, short hats |
| 3 | DNB | Tight punchy kick, crisp snare, ghost snare, ride and bell, fast hats |
| 4 | BOOMBAP | Fat soft kick, warm snare, side stick, tom, crash |
| 5 | TECHNO | Deep clean kick, wooden bell, snare and clap, ride |
| 6 | AFRO | Low drum, conga, timbale-like high snare, snare, splash |
| 7 | GARAGE | Round kick, glass bell, rim, crisp clap, crash |

How they were designed:

- **Kicks** use a sine with a fast pitch drop of about an octave over 20-30 ms, then a clean
  decay. The click is one of the built-in transient samples (kick or beater), not distortion.
- **Snares** mix a tuned body (175-230 Hz) with noise through a unity band pass around 3-4.5 kHz,
  plus the built-in snare transient. Most of the sound sits where a real snare's wires are, not in
  the hiss above 10 kHz.
- **The second snare** (voice 3) is tuned about a fifth or more above the main snare and is
  shorter, for ghost notes and fills.
- **Claps** use the snare's repeat function: 3-4 noise bursts about 15 ms apart through a resonant
  band pass at 1.1-1.5 kHz, then a short tail.
- **Hats** are 3-operator FM metal (square carrier, noise and square modulators at 1.41 and 2.12
  times the carrier) through a unity band pass at 8-10 kHz. That keeps them crisp without
  fizz. The open hat uses the same metal with a slightly lower filter, so it sounds fuller.
- **Cymbals** are the same idea with longer decays. Ride uses sine modulators for a clearer ping
  and a stick transient.
- **Bells** are two-operator FM at non-integer ratios (1.41, 1.48, 2.76, 3.5), so they sound
  like metal or wood rather than a synth.
- **Levels** were set automatically: each voice was rendered and its volume set so the kit is
  balanced (kick loudest, then snare, toms, hats and cymbals). Velocity controls volume on every
  voice.

The kits are made by [tools/kits/make_kits.py](tools/kits/make_kits.py). Run it again after
changing the recipes in [tools/kits/recipes.py](tools/kits/recipes.py):

```sh
make -C tools/golem-render           # builds the renderer (used to set the levels)
python3 tools/kits/make_kits.py --out kits/proj20 --previews /tmp/previews
```

To use one kit in another project, copy its `.snd` file into that project's folder and rename
it to a free slot number (for example `12-HOUSE.snd`).

### Loading a kit

Press Load/Save, turn the encoder to a kit and press the encoder. The whole kit is applied at
once (the stock firmware sent it one parameter per audio block, so the change could take a
moment to be heard), and `ok` appears next to the kit that is loaded. A short press of the
encoder is no longer lost while the module is busy. If the morph is not at 0, the kit is
blended with the morph kit right away as well.

Morphing blends voice 7, the FX sends, sample start/length and hat velocity pitch with the other
parameters. The choke and the voice 7 output, like the other outputs, always come from the
loaded kit.

## 6. Screensaver, CV5 clock and tempo

### Screensaver

When no knob, button or the encoder is touched for a while, the display switches to the OLED's
graphic mode (100 x 16 pixels) and shows an animation. Any knob, button or the encoder brings the
menu back. Triggers do not wake it (same as stock).

Global settings page (hold shift and press Load/Save):

| Short | Setting | Values |
|---|---|---|
| `ssv` | Screensaver | `off`, `all` (alien and meter in turn, default), `glm` alien, `mtr` beat meter |
| `tim` | Screensaver time | `2m` (default), `5m`, `10m`, `10s`, `30s`, `1m` |
| `bt` | Beat voice | `1`-`7`: the voice whose hits give the tempo when there is no clock (default 1) |
| `cv5` | CV5 mode | `cv` (stock, default), `1pq`, `4pq`, `24p`: clock with 1, 4 or 24 pulses per quarter note |
| `out` | Output level | `0dB` (stock, default) to `+12` in 2 dB steps, on all four outputs. Above 0 dB a soft limiter rounds off peaks that would pass full scale (linear up to 70 % of full scale) |

Scenes:

- **Start and end**: a flying saucer beams the alien down when the screensaver starts, and beams
  it up again (0.7 s) when a knob or button ends it. Leaving the graphic mode runs the display's whole
  start-up sequence again (`lcd_reinit` in `lcd.c`: the soft reset that brings the 4-bit bus back in step, then
  the set-up, about 0.6 s with the audio running), so the menu text comes back in the right places and in the
  right font.
- **The panel's cells**: the OLED is a character display, so its pixels sit in 5 x 8 cells with dark
  gaps between them that no firmware can light. The alien is exactly 2 x 2 cells (10 x 16) and steps one
  cell at a time, so the vertical gap always runs between its eyes and the horizontal one at its neck;
  text is one small 3x5 letter per cell. The preview GIFs draw the gaps.
- **Alien** (`glm`): a little alien with an egg-shaped head, big slanted eyes walks
  one step per beat between the kit name and the tempo. Kick: it squashes and a shock wave runs along the
  ground. Snare/clap: arms up. Tom/perc (voice 3): a small hop. Cymbal: stars. Hats: it blinks.
  The tempo is not shown (it only drives the animation). The kit name, in small 3x5 letters, (without its slot number)
  is written in alien letters that decode into real ones for a moment when the alien lands and on
  a snare (at most every few seconds).
- **Beat meter**: 50 one-pixel columns from the bottom up. The 7 voices spread from left (kick) to
  right (open hat), and a wave runs along the columns once per beat, so they rise and fall together.
  Peak marks fall slowly.
- **Resting**: after 4 s without a hit, the alien lies on its back next to the kit name (big
  letters), knee up, breathing, with Z's. They swap sides every minute so the OLED does not burn in.
  The next hit wakes it (`!`).

With `all`, the scene changes every 24 beats (every 20 s without a tempo).

The animation is sent column by column, only what changed, while the audio keeps running. The
graphic mode commands (`0x1F` graphic, `0x40|row`, `0x80|column`, `0x17` back to text) are those
of the WS0010 controller in the Winstar OLEDs; they are **not tested on the module yet**.
`tools/golem-render/screen` renders the scenes to GIFs on a PC (`make && python3 gif.py`).

### CV5 as a clock

With `cv5` set to `1pq`, `4pq` or `24p`, CV5 takes a clock (any pulse that swings at least about
1/10 of the input range; the threshold follows the signal). CV5 is then no longer a mod matrix
source. The clock stops counting 2 s after the last pulse. Without a clock, the tempo comes from
the hits of the beat voice (80-160 BPM, folded into that range), and stops about 4 beats after the
last hit.

The tempo is used by:

- the screensaver;
- **LFO sync**: each LFO has a `snc` setting again (mod page of the voice, second page), with the
  stock values `off`, `4/1` ... `1/32` (`1/1` = one cycle per bar). With a tempo the LFO runs at that
  rate, and with a CV5 clock it also starts its cycles on the beat. Without a tempo it runs free
  at its rate knob;
- **delay in note values**: delay types `DlS` and `PpS` are the delay and ping pong with a synced
  time. The time knob then picks `32`, `16t`, `16`, `16d`, `8t`, `1/8`, `8d`, `1/4` (shown in the
  menu). A time longer than the delay memory (0.74 s, ping pong 0.37 s) is halved. Without a tempo
  the knob sets the time as usual.

## 7. Desktop renderer

`tools/golem-render` builds the real sound engine for a PC (Linux or macOS, `cc` and `make`) and
renders a kit to a WAV file:

```sh
make -C tools/golem-render
tools/golem-render/render kit.snd score.txt out.wav [-t seconds] [-p param=value] [-s sample.wav]
```

`score.txt` has one hit per line: `time_in_seconds voice(1-7) velocity`. `-p` changes a kit
parameter by number (see `Core/Inc/Parameters.h`), and `-s` loads a 16-bit WAV as a user sample:
`-s file.wav` as a shared sample, `-s file.wav@3` as a sample of voice 3.
It was used to test the choke, FX sends, samples and the kits.

`tools/golem-render/sdtest` runs the real sample loader (`UserSamples.c`) against a folder that
stands in for the SD card and a file that stands in for the flash. `python3 run_test.py` checks
the first copy, per-voice lists, packing, no erase on a second start, copy again after a change
or an interrupted copy, an over-full card and an empty card.

`tools/golem-render/uitest` runs the real menu, button handler, kit loading, FatFs (on a RAM disk),
sample loader and sound engine together (`make -C tools/golem-render/uitest`, then in that folder):

- `./uitest load`: Load/Save, turn, click; the kit plays right away and the display shows `ok`.
- `./uitest mix`: voice 7 on every output, voice 6 and 7 apart, choke on and off, the FX send with
  every effect (no send = silent effect, dry/wet 0 = no return, voice output unchanged, voice on
  the FX bus not doubled), every effect on a single jack, morph of the new parameters, save and
  reload, power cycle (tmp kit), upgrade of stock and Golem 1 kits, hat velocity pitch.
- `./uitest samples SAMPLES KITS`: per-voice sample lists, the waveform knob range of every voice
  (and back to the samples after a built-in wave), and every sample voice of every kit sounds.
  `UITEST_NOFLASH=1` and `UITEST_FLASHFAIL=1` run it as if the flash could not be used.
- `./uitest clock [KITS]`: CV5 clock at 1/4/24 ppq and other tempos, clock stop, a CV that is not
  a clock, tempo from the beat voice (4/4, syncopated, snare on 2 and 4), LFO sync rates and the
  beat lock, synced delay and ping pong times, and the screensaver (timeout, graphic mode, follows
  the beat, wakes on the encoder, off, every scene) with the OLED's graphic memory emulated.

`tools/golem-render/cpu` builds the engine for the Cortex-M7 with the firmware's flags and runs it
in QEMU (`qemu-system-arm` from xPack) to count instructions per audio block: `make -C tools/golem-render/cpu run`.

## Parameter numbers (kit file format)

New parameters are added after the CV routing ones, so old kit files still load (missing bytes
read as 0):

| Number | Parameter |
|---|---|
| 301 | kit marker (0x48 for current Golem 2 kits, 0x47 for the first test builds; not shown in the menu) |
| 302-328 | open hat (voice 7) parameters, `PAR_HH7_*`, 328 = choke |
| 329-335 | FX send voice 1-7 |
| 336-342 | sample start voice 1-7 |
| 343-349 | sample length voice 1-7 |
| 350-351 | velocity to pitch, closed hat (6) and open hat (7) |

Parameters above 255 are sent inside the firmware as a third CC page (status `0xD9`).

## Not tested on hardware yet

Everything above was built and tested in the desktop renderer, which runs the same engine code.
These still need a check on the module: the new menu pages and their texts, loading samples from
a real SD card (speed and memory), the first flash copy on your chip (the start-up screen now
says whether it worked), and the real CPU load with the reverb (estimated above), and the screensaver's graphic mode on
the OLED and a clock on CV5 (very short pulses, under about 2 ms, may be missed).
