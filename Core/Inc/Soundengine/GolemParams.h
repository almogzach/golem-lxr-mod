/*
 * GolemParams.h
 *
 * GOLEM 2: kit parameters above 255 (open hi-hat voice 7 and the per voice FX send).
 * They arrive as CC3 messages from the menu and are applied here.
 *
 * Copyright (C) 2012-2026 Erica Synths
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * This file is part of the LXR firmware. It is licensed under the GNU General
 * Public License version 3, with the additional permission and terms in
 * NOTICE.md. See LICENSE and NOTICE.md in the root of the repository.
 */

#ifndef GOLEMPARAMS_H_
#define GOLEMPARAMS_H_

#include <stdint.h>

/** PAR_HH7_VALID holds this value in kits saved with GOLEM 2. Any other value (0 in kits of the
 *  official firmware, 0..3 in kits of Golem 1, which stored FX bus B settings there) marks a kit
 *  that is upgraded on load. */
#define GOLEM_KIT_MARKER	0x48
/** marker of the first GOLEM 2 test builds (voice 7 and sends, but no sample start/length or
 *  hat velocity pitch yet) */
#define GOLEM_KIT_MARKER_V1	0x47

/** first and last GOLEM 2 kit parameter */
#define GOLEM_FIRST_PARAM	PAR_HH7_VALID
#define GOLEM_LAST_PARAM	PAR_HH7_VEL_PITCH

/** 1 if paramNr is one of the GOLEM 2 kit parameters */
uint8_t golem_isGolemParam(uint16_t paramNr);

/** apply one GOLEM 2 parameter to the sound engine */
void golem_setParam(uint16_t paramNr, uint8_t value);

/** Upgrade a kit saved without voice 7 (copies the old shared hat to voice 7) and
 *  apply all GOLEM 2 parameters of the kit to the sound engine. */
void golem_applyKitParams(uint8_t* params);

/** Upgrade a kit parameter array in place (no sound engine change). Used for kits in RAM. */
void golem_upgradeKit(uint8_t* params);

/** voice (0..6) whose sample list an oscillator waveform parameter uses, or 0xff for other parameters */
uint8_t golem_sampleVoiceForParam(uint16_t paramNr);

/** 1 for parameters that must not be morphed (routing, choke, the valid flag) */
uint8_t golem_isMorphExcluded(uint16_t paramNr);

#endif /* GOLEMPARAMS_H_ */
