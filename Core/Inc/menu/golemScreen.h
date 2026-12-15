/*
 * golemScreen.h
 *
 * GOLEM 2 screensaver: animations in the OLED's 100x16 pixel graphic mode that follow the
 * beat. Scenes: the golem (a small stone creature that dances to the hits and chills when
 * nothing plays), a beat meter, and a drum roll. See GOLEM.md.
 *
 * Copyright (C) 2012-2026 Erica Synths
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * This file is part of the LXR firmware. It is licensed under the GNU General
 * Public License version 3, with the additional permission and terms in
 * NOTICE.md. See LICENSE and NOTICE.md in the root of the repository.
 */

#ifndef GOLEMSCREEN_H_
#define GOLEMSCREEN_H_

#include <stdint.h>

#define GOLEM_SCREEN_W 100
#define GOLEM_SCREEN_H 16

/** screensaver setting (global parameter PAR_SCREENSAVER_ON_OFF) */
enum
{
	GOLEM_SAVER_OFF,
	GOLEM_SAVER_ALL,		/**< rotate between the scenes */
	GOLEM_SAVER_GOLEM,
	GOLEM_SAVER_METER,
	GOLEM_SAVER_ROLL,
	GOLEM_SAVER_NUM
};

/** scenes */
enum
{
	GOLEM_SCENE_GOLEM,
	GOLEM_SCENE_METER,
	GOLEM_SCENE_ROLL,
	GOLEM_SCENE_IDLE,		/**< nothing plays: the golem chills next to the kit name */
};

/** frame buffer: [row of 8 pixels][column], bit 0 = top pixel of the row (OLED GDRAM layout) */
typedef uint8_t GolemFrame[2][GOLEM_SCREEN_W];

/** a voice was triggered (trigger queue) */
void golemScreen_hit(uint8_t voice, uint8_t vel);
/** the screensaver starts */
void golemScreen_start(uint32_t nowMs);
/** draw the frame for time nowMs with the given setting (GOLEM_SAVER_*); returns the scene drawn.
 *  The first GOLEM_INTRO_MS after golemScreen_start: a flying saucer beams the alien down */
uint8_t golemScreen_render(uint32_t nowMs, uint8_t setting, GolemFrame fb);
/** the end: the saucer beams the alien up. t = ms since the end began; returns 0 when done */
uint8_t golemScreen_renderOutro(uint32_t t, GolemFrame fb);

#define GOLEM_INTRO_MS 1800
#define GOLEM_OUTRO_MS 700

/** OLED driver: switch to graphic mode and keep sending frames. Call every main loop pass while
 *  the screensaver runs; returns 0 while it is busy with the display. */
uint8_t golemScreen_service(uint8_t setting);
/** OLED driver: back to character mode; returns 1 when done (call until it does) */
uint8_t golemScreen_leave(void);

// provided by the firmware (or by the preview tool)
/** current loudness of a voice 0..1 (its amp envelope times its volume) */
float golemScreen_voiceLevel(uint8_t voice);
/** name of the loaded kit, 8 characters */
void golemScreen_kitName(char name[9]);

#endif /* GOLEMSCREEN_H_ */
