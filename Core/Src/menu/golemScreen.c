/*
 * golemScreen.c
 *
 * GOLEM 2 screensaver. The OLED (Winstar, WS0010 controller) has a graphic mode with 100x16
 * pixels; this file draws animated scenes into a frame buffer that follow the hits and the
 * tempo (GolemClock), and sends the changed parts of each frame to the display without
 * blocking the audio. See golemScreen.h and GOLEM.md.
 *
 * Copyright (C) 2012-2026 Erica Synths
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * This file is part of the LXR firmware. It is licensed under the GNU General
 * Public License version 3, with the additional permission and terms in
 * NOTICE.md. See LICENSE and NOTICE.md in the root of the repository.
 */

#include "menu/golemScreen.h"
#include "Soundengine/GolemClock.h"
#include <string.h>
#include <math.h>

#define W GOLEM_SCREEN_W
#define H GOLEM_SCREEN_H

/** no hit for this long: the golem goes to rest */
#define IDLE_AFTER_MS 4000
/** without a tempo, the "all" setting changes scene this often */
#define ROTATE_MS 20000
/** with a tempo, the "all" setting changes scene every this many beats (the beat count wraps
 *  every 48 beats, so 16 gives the 3 scenes 16 beats each) */
#define ROTATE_BEATS 16
/** the golem walks between these x positions */
#define GOLEM_X_MIN 33
#define GOLEM_X_MAX 71

//===================================================================================
// drawing
//===================================================================================
static inline void px(GolemFrame fb, int x, int y, int on)
{
	if(x < 0 || x >= W || y < 0 || y >= H) return;
	if(on) fb[y >> 3][x] |= (uint8_t)(1u << (y & 7));
	else fb[y >> 3][x] &= (uint8_t)~(1u << (y & 7));
}
static inline void pxXor(GolemFrame fb, int x, int y)
{
	if(x < 0 || x >= W || y < 0 || y >= H) return;
	fb[y >> 3][x] ^= (uint8_t)(1u << (y & 7));
}
static void rect(GolemFrame fb, int x, int y, int w, int h, int on)
{
	for(int j=0;j<h;j++) for(int i=0;i<w;i++) px(fb, x+i, y+j, on);
}
/** sprite from text rows ('#' = pixel). opaque: '.' clears the pixel */
static void sprite(GolemFrame fb, const char* const* rows, int w, int h, int x, int y, int flip, int opaque)
{
	for(int j=0;j<h;j++)
	{
		for(int i=0;i<w;i++)
		{
			const char c = rows[j][flip ? (w-1-i) : i];
			if(c == '#') px(fb, x+i, y+j, 1);
			else if(opaque && c == '.') px(fb, x+i, y+j, 0);
		}
	}
}
// --- 3x5 font: 5 rows of 3 bits (bit 2 = left) ---
static const uint8_t font3x5[][5] =
{
	{7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},	// 0-4
	{7,4,7,1,7},{7,4,7,5,7},{7,1,2,2,2},{7,5,7,5,7},{7,5,7,1,7},	// 5-9
	{2,5,7,5,5},{6,5,6,5,6},{3,4,4,4,3},{6,5,5,5,6},{7,4,6,4,7},	// A-E
	{7,4,6,4,4},{3,4,5,5,3},{5,5,7,5,5},{7,2,2,2,7},{1,1,1,5,2},	// F-J
	{5,5,6,5,5},{4,4,4,4,7},{5,7,7,5,5},{6,5,5,5,5},{2,5,5,5,2},	// K-O
	{6,5,6,4,4},{2,5,5,6,3},{6,5,6,5,5},{3,4,2,1,6},{7,2,2,2,2},	// P-T
	{5,5,5,5,7},{5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},{5,5,2,2,2},	// U-Y
	{7,1,2,4,7},													// Z
	{0,0,7,0,0},{0,0,0,0,2},{2,2,2,0,2},{1,1,2,4,4},{0,0,0,0,0},	// - . ! / space
};
static int fontIndex(char c)
{
	if(c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
	if(c >= '0' && c <= '9') return c - '0';
	if(c >= 'A' && c <= 'Z') return 10 + c - 'A';
	switch(c)
	{
	case '-': return 36;
	case '.': return 37;
	case '!': return 38;
	case '/': return 39;
	default:  return 40;
	}
}
/** text in the 3x5 font, scale 1 or 2; returns the width drawn */
static int text(GolemFrame fb, const char* s, int x, int y, int scale, int opaque)
{
	const int x0 = x;
	for(; *s; s++)
	{
		const uint8_t* g = font3x5[fontIndex(*s)];
		for(int r=0;r<5;r++)
			for(int c=0;c<3;c++)
			{
				const int on = (g[r] >> (2-c)) & 1;
				if(!on && !opaque) continue;
				for(int sy=0;sy<scale;sy++)
					for(int sx=0;sx<scale;sx++)
						px(fb, x + c*scale + sx, y + r*scale + sy, on);
			}
		x += 4*scale;
	}
	return x - x0 - scale;
}

// --- 5x7 font for the kit name and the tempo: 5 columns, bit 0 = top ---
static const uint8_t font5x7[][5] =
{
	{0x3E,0x51,0x49,0x45,0x3E},{0x00,0x42,0x7F,0x40,0x00},{0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4B,0x31},	// 0-3
	{0x18,0x14,0x12,0x7F,0x10},{0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},	// 4-7
	{0x36,0x49,0x49,0x49,0x36},{0x06,0x49,0x49,0x29,0x1E},													// 8-9
	{0x7E,0x11,0x11,0x11,0x7E},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},{0x7F,0x41,0x41,0x22,0x1C},	// A-D
	{0x7F,0x49,0x49,0x49,0x41},{0x7F,0x09,0x09,0x09,0x01},{0x3E,0x41,0x49,0x49,0x7A},{0x7F,0x08,0x08,0x08,0x7F},	// E-H
	{0x00,0x41,0x7F,0x41,0x00},{0x20,0x40,0x41,0x3F,0x01},{0x7F,0x08,0x14,0x22,0x41},{0x7F,0x40,0x40,0x40,0x40},	// I-L
	{0x7F,0x02,0x0C,0x02,0x7F},{0x7F,0x04,0x08,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},{0x7F,0x09,0x09,0x09,0x06},	// M-P
	{0x3E,0x41,0x51,0x21,0x5E},{0x7F,0x09,0x19,0x29,0x46},{0x46,0x49,0x49,0x49,0x31},{0x01,0x01,0x7F,0x01,0x01},	// Q-T
	{0x3F,0x40,0x40,0x40,0x3F},{0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},{0x63,0x14,0x08,0x14,0x63},	// U-X
	{0x07,0x08,0x70,0x08,0x07},{0x61,0x51,0x49,0x45,0x43},													// Y-Z
	{0x08,0x08,0x08,0x08,0x08},{0x00,0x60,0x60,0x00,0x00},{0x00,0x00,0x5F,0x00,0x00},{0x20,0x10,0x08,0x04,0x02},	// - . ! /
	{0x00,0x00,0x00,0x00,0x00},																				// space
};
/** one 5x7 glyph (columns) at x, y, scale 1 or 2 */
static void glyph5x7(GolemFrame fb, const uint8_t* g, int x, int y, int scale)
{
	for(int c=0;c<5;c++)
		for(int r=0;r<7;r++)
			if((g[c] >> r) & 1)
				for(int sy=0;sy<scale;sy++) for(int sx=0;sx<scale;sx++) px(fb, x + c*scale + sx, y + r*scale + sy, 1);
}
/** made-up alien letter for character ch (variant v): mirror-symmetric strokes */
static void alienGlyph(uint8_t g[5], char ch, uint8_t v)
{
	uint16_t h = (uint16_t)((uint8_t)ch * 251u + v * 97u + 17u);
	for(int c=0;c<3;c++)
	{
		h = (uint16_t)(h * 75u + 74u);
		uint8_t col = (uint8_t)((h >> 7) & 0x7F);
		if(c == 2) col |= 0x41;			// a spine: top and bottom in the middle
		if(c == 0) col &= 0x3E;			// rounder outer edge
		g[c] = col; g[4-c] = col;
	}
}
static int text5Width(const char* s, int scale) { int n = (int)strlen(s); return n ? n*6*scale - scale : 0; }
static void text5(GolemFrame fb, const char* s, int x, int y, int scale)
{
	for(; *s; s++, x += 6*scale) glyph5x7(fb, font5x7[fontIndex(*s)], x, y, scale);
}

// --- the kit name in alien letters, decoded into real ones for a while on the snare ---
#define DECODE_STEP_MS 70		// one letter after the other
#define DECODE_SCRAMBLE_MS 140	// scrambling before a letter settles
#define DECODE_HOLD_MS 1500		// the real name stays this long
#define DECODE_REST_MS 3000		// alien letters at least this long before the next decode
static uint32_t decodeStart, decodeEnd;
static uint8_t decodeOn;
static void decodeTrigger(uint32_t now, int n)
{
	(void)n;
	if(decodeOn || (decodeEnd && (now - decodeEnd) < DECODE_REST_MS)) return;
	decodeOn = 1;
	decodeStart = now;
}
/** 0 alien, 1 scrambling, 2 real */
static int decodeState(uint32_t now, int i, int n)
{
	if(!decodeOn) return 0;
	const uint32_t t = now - decodeStart;
	const uint32_t in = (uint32_t)(i * DECODE_STEP_MS);
	const uint32_t out = (uint32_t)(n * DECODE_STEP_MS + DECODE_SCRAMBLE_MS + DECODE_HOLD_MS + (n - 1 - i) * DECODE_STEP_MS);
	if(t < in) return 0;
	if(t < in + DECODE_SCRAMBLE_MS) return 1;
	if(t < out) return 2;
	if(t < out + DECODE_SCRAMBLE_MS) return 1;
	return 0;
}
static void drawName(GolemFrame fb, const char* s, int x, int y, uint32_t now)
{
	const int n = (int)strlen(s);
	if(decodeOn && (now - decodeStart) > (uint32_t)(2*n*DECODE_STEP_MS + 2*DECODE_SCRAMBLE_MS + DECODE_HOLD_MS)) { decodeOn = 0; decodeEnd = now ? now : 1; }
	for(int i=0;i<n;i++, x += 6)
	{
		const int st = decodeState(now, i, n);
		if(s[i] == ' ' && st != 1) continue;
		uint8_t g[5];
		if(st == 2) { memcpy(g, font5x7[fontIndex(s[i])], 5); }
		else { alienGlyph(g, s[i], (uint8_t)(st == 1 ? (now / 35u) : 0)); }
		glyph5x7(fb, g, x, y, 1);
	}
}
static void line(GolemFrame fb, int x0, int y0, int x1, int y1)
{
	const int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
	const int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
	int err = dx + dy;
	for(;;)
	{
		px(fb, x0, y0, 1);
		if(x0 == x1 && y0 == y1) break;
		const int e2 = 2*err;
		if(e2 >= dy) { err += dy; x0 += sx; }
		if(e2 <= dx) { err += dx; y0 += sy; }
	}
}

//===================================================================================
// sprites: the golem, 9 x 13
//===================================================================================
static const char* const golemStand[13] = {
	"...###...",
	"..#####..",
	".#######.",
	"#...#...#",
	"##..#..##",
	".#######.",
	"..#####..",
	"...###...",
	"....#....",
	"..#####..",
	".#.###.#.",
	"...#.#...",
	"..##.##..",
};
static const char* const golemArmsUp[13] = {
	"...###...",
	"..#####..",
	".#######.",
	"#...#...#",
	"##..#..##",
	".#######.",
	"#.#####.#",
	"#..###..#",
	".#..#..#.",
	"..#####..",
	"...###...",
	"...#.#...",
	"..##.##..",
};
static const char* const golemStep[13] = {
	"...###...",
	"..#####..",
	".#######.",
	"#...#...#",
	"##..#..##",
	".#######.",
	"..#####..",
	"...###...",
	"....#....",
	"..#####..",
	".#.###.#.",
	"...#..#..",
	"..##..##.",
};
/** blink: the big eyes (rows 3 and 4) closed to slits */
static const char* const eyesClosed[2] = {"#########", "#.##.##.#"};

//===================================================================================
// state
//===================================================================================
typedef struct { float x, y, vx, vy; uint16_t life, age; uint8_t kind; } Particle;
enum { P_DOT, P_NOTE, P_STAR, P_Z };
#define NUM_PARTICLES 28
static Particle particles[NUM_PARTICLES];

static volatile uint8_t evHead, evTail;
static struct { uint8_t voice, vel; } events[16];

static uint32_t lastMs;
static float golemX = 45;
static int8_t golemDir = 1;
static uint32_t armsUpUntil, squashUntil, blinkUntil, wakeUntil;
static uint32_t lastBeatIdx = 0xffffffff;
static uint8_t stepFrame;
static uint32_t shockStart; static float shockX;
static uint32_t idleSince;
static uint8_t wasIdle = 1;
static uint32_t nextZ;
static uint32_t sceneStartMs;
static uint8_t rotScene;
static float peaks[7];
static uint8_t rollGrid[16];		// bit per voice
static uint8_t rollLastStep = 0xff;
static uint16_t rng = 0x1234;
static uint32_t introStart;
static uint8_t introOn;
static int alienX = 45;		// where the alien stands for the saucer (golem x, or the middle of the resting alien)
static char lastKit[9];

static uint8_t rnd(void) { rng = (uint16_t)(rng * 75u + 74u); return (uint8_t)(rng >> 8); }

static void spawn(uint8_t kind, float x, float y, float vx, float vy, uint16_t life)
{
	for(int i=0;i<NUM_PARTICLES;i++)
	{
		if(particles[i].life == 0)
		{
			particles[i] = (Particle){x, y, vx, vy, life, 0, kind};
			return;
		}
	}
}

void golemScreen_hit(uint8_t voice, uint8_t vel)
{
	const uint8_t next = (uint8_t)((evHead + 1) & 15);
	if(next == evTail) return;	// full: drop
	events[evHead].voice = voice;
	events[evHead].vel = vel;
	evHead = next;
}

void golemScreen_start(uint32_t nowMs)
{
	memset(particles, 0, sizeof particles);
	evTail = evHead;
	lastMs = nowMs;
	sceneStartMs = nowMs;
	idleSince = nowMs;
	wasIdle = 1;
	rollLastStep = 0xff;
	memset(rollGrid, 0, sizeof rollGrid);
	introStart = nowMs;
	introOn = 1;
}

//===================================================================================
// scenes
//===================================================================================
static float beatPos;
static float tempoMs;

static void handleEvents(uint32_t now, uint8_t scene)
{
	while(evTail != evHead)
	{
		const uint8_t v = events[evTail].voice;
		const uint8_t vel = events[evTail].vel;
		evTail = (uint8_t)((evTail + 1) & 15);
		const float s = 0.5f + vel / 254.f;
		const float hx = golemX + 4.5f;

		if(scene == GOLEM_SCENE_ROLL && tempoMs > 0)
		{
			const uint8_t step = (uint8_t)((int)floorf(beatPos * 4.f + 0.5f) & 15);
			rollGrid[step] |= (uint8_t)(1u << v);
		}
		switch(v)
		{
		case 0: case 1:		// kick: squash, shock wave along the ground
			squashUntil = now + 90;
			shockStart = now; shockX = hx;
			break;
		case 2:				// tom / perc: a note floats up
			spawn(P_NOTE, hx + (rnd() & 7) - 3, 4, (golemDir ? 0.4f : -0.4f) * s, -0.9f * s, 700);
			break;
		case 3:				// snare / clap: arms up, sparks from the hands, the kit name decodes
			decodeTrigger(now, (int)strlen(lastKit));
			armsUpUntil = now + 160;
			for(int i=0;i<5;i++)
			{
				const float side = (i & 1) ? 1.f : -1.f;
				spawn(P_DOT, hx + side*4, 2, side * (0.6f + (rnd() & 15) / 16.f) * s, -(0.8f + (rnd() & 15) / 12.f) * s, 420);
			}
			break;
		case 4:				// cymbal: stars in the sky
			for(int i=0;i<3;i++) spawn(P_STAR, (float)(rnd() % W), (float)(1 + (rnd() & 7)), 0, 0, (uint16_t)(400 + vel*4));
			break;
		case 5:				// closed hat: blink
			blinkUntil = now + 60;
			break;
		case 6:				// open hat: a spark from the head
			spawn(P_DOT, hx, -1, 0.3f * ((rnd() & 1) ? 1 : -1), -0.4f, 300);
			blinkUntil = now + 120;
			break;
		}
	}
}

static void updateParticles(uint32_t dt)
{
	const float k = dt / 16.f;	// speeds are per 16 ms
	for(int i=0;i<NUM_PARTICLES;i++)
	{
		Particle* p = &particles[i];
		if(!p->life) continue;
		p->age = (uint16_t)(p->age + dt);
		if(p->age >= p->life) { p->life = 0; continue; }
		p->x += p->vx * k;
		p->y += p->vy * k;
		if(p->kind == P_DOT) p->vy += 0.05f * k;	// sparks fall back
	}
}

static const uint8_t noteGlyph[5] = {3, 3, 2, 6, 6};	// a small note
static void drawParticles(GolemFrame fb, uint32_t now)
{
	for(int i=0;i<NUM_PARTICLES;i++)
	{
		const Particle* p = &particles[i];
		if(!p->life) continue;
		const int x = (int)p->x, y = (int)p->y;
		switch(p->kind)
		{
		case P_DOT:  px(fb, x, y, 1); break;
		case P_NOTE:
			for(int r=0;r<5;r++) for(int c=0;c<3;c++) if((noteGlyph[r] >> (2-c)) & 1) px(fb, x+c, y+r, 1);
			break;
		case P_STAR:
		{
			// twinkle: a plus that shrinks to a dot
			const int big = p->age < p->life / 2;
			if(((now / 60) + i) % 5 == 0) break;
			px(fb, x, y, 1);
			if(big) { px(fb, x-1, y, 1); px(fb, x+1, y, 1); px(fb, x, y-1, 1); px(fb, x, y+1, 1); }
			break;
		}
		case P_Z:
			text(fb, "Z", x, y, 1, 0);
			break;
		}
	}
}

/** BPM top right and the beat in the bar as 4 dots below it */
static void drawTempo(GolemFrame fb)
{
	char b[5] = "---";
	const float bpm = tempoMs > 0 ? 60000.f / tempoMs : 0;
	if(bpm > 0)
	{
		const int n = (int)(bpm + 0.5f);
		if(n >= 100) { b[0] = (char)('0' + n/100); b[1] = (char)('0' + (n/10)%10); b[2] = (char)('0' + n%10); b[3] = 0; }
		else { b[0] = (char)('0' + n/10); b[1] = (char)('0' + n%10); b[2] = 0; }
	}
	text5(fb, b, W - text5Width(b, 1), 0, 1);
	if(bpm > 0)
	{
		const int beat = (int)floorf(beatPos) & 3;
		for(int i=0;i<4;i++)
		{
			const int x = W - 14 + i*4;
			px(fb, x, 10, 1);
			if(i == beat) { px(fb, x+1, 10, 1); px(fb, x, 9, 1); px(fb, x+1, 9, 1); }
		}
	}
}

static void sceneGolem(GolemFrame fb, uint32_t now, char* kit)
{
	// one step per beat, turn at the edges
	if(tempoMs > 0)
	{
		const uint32_t beatIdx = (uint32_t)floorf(beatPos);
		if(beatIdx != lastBeatIdx)
		{
			lastBeatIdx = beatIdx;
			stepFrame ^= 1;
			golemX += golemDir * 3;
			// walk between the kit name (top left) and the tempo (top right)
			const int xMin = text5Width(kit, 1) + 3 > GOLEM_X_MIN ? text5Width(kit, 1) + 3 : GOLEM_X_MIN;
			if(golemX > GOLEM_X_MAX) { golemX = (float)GOLEM_X_MAX; golemDir = -1; }
			if(golemX < xMin) { golemX = (float)xMin; golemDir = 1; }
		}
	}

	// ground: dashes that move with the steps, and the kick's shock wave
	const int scroll = tempoMs > 0 ? (int)floorf(beatPos * 4.f) : 0;
	for(int x=0;x<W;x++) if(((x + scroll*golemDir) & 3) == 0) px(fb, x, 15, 1);
	if(now - shockStart < 260)
	{
		const float r = (now - shockStart) * 0.09f;
		for(int s=-1;s<=1;s+=2)
		{
			const int x = (int)(shockX + s*(3 + r));
			px(fb, x, 14, 1); px(fb, x, 15, 1); px(fb, x + s, 15, 1);
		}
	}

	// kit name top left, tempo top right
	drawName(fb, kit, 0, 0, now);
	drawTempo(fb);
	drawParticles(fb, now);

	// the golem: bob on the off-beat, squash on the kick, arms up on the snare
	const int squash = now < squashUntil;
	const float half = tempoMs > 0 ? beatPos - floorf(beatPos) : 0;
	const int bob = (tempoMs > 0 && half > 0.45f && half < 0.8f) ? -1 : 0;
	const int y = 2 + bob + squash;
	const int x = (int)golemX;
	const char* const* body = now < armsUpUntil ? golemArmsUp : (stepFrame ? golemStep : golemStand);
	const int flip = golemDir < 0;
	if(squash)
	{
		// rows 0..9 one pixel lower, short legs
		sprite(fb, body, 9, 10, x, y, flip, 1);
		static const char* const legs[2] = {"..##.##..", ".##...##."};
		sprite(fb, legs, 9, 2, x, y + 10, flip, 1);
	}
	else
	{
		sprite(fb, body, 9, 13, x, y, flip, 1);
	}
	if(now < blinkUntil && body != golemArmsUp)
	{
		sprite(fb, eyesClosed, 9, 2, x, y + 3, flip, 1);
	}
	if(now < wakeUntil) text(fb, "!", x + 10, y - 1, 1, 0);
}

static void sceneIdle(GolemFrame fb, uint32_t now, char* kit)
{
	// swap sides every minute so the OLED does not burn in
	const int left = ((now / 60000u) & 1) == 0;
	const int scale = text5Width(kit, 2) <= W - 26 ? 2 : 1;
	const int nameW = text5Width(kit, scale);
	const int nameX = left ? 2 : W - 2 - nameW;
	text5(fb, kit, nameX, scale == 2 ? 1 : 5, scale);

	// the golem on its back (head to the right): one knee up, a hand behind the head, breathing
	const int gx = left ? W - 22 : 2;
	const int breath = ((now / 1100u) & 1);
	for(int x=0;x<W;x++) if((x & 3) == 0) px(fb, x, 15, 1);
	rect(fb, gx + 5, 12, 8, 3, 1);				// thin body
	px(fb, gx + 5, 12, 0); px(fb, gx + 12, 12, 0);
	if(breath) rect(fb, gx + 7, 11, 4, 1, 1);	// the belly rises
	rect(fb, gx + 1, 13, 5, 2, 1);				// straight leg
	line(fb, gx + 6, 13, gx + 3, 9);			// bent leg: thigh up to the knee
	line(fb, gx + 3, 9, gx + 1, 12);			// shin down to the foot
	px(fb, gx + 0, 12, 1);
	px(fb, gx + 13, 13, 1);						// neck
	// the long alien head lying on the ground: narrow chin at the neck, big dome to the right
	rect(fb, gx + 14, 12, 1, 3, 1);
	rect(fb, gx + 15, 11, 1, 4, 1);
	rect(fb, gx + 16, 10, 4, 5, 1);
	rect(fb, gx + 20, 10, 1, 4, 1);
	rect(fb, gx + 21, 11, 1, 2, 1);
	px(fb, gx + 16, 11, 0); px(fb, gx + 17, 11, 0); px(fb, gx + 18, 12, 0);	// the big eye, closed

	// Z Z Z
	if((int32_t)(now - nextZ) >= 0)
	{
		nextZ = now + 1400;
		spawn(P_Z, (float)(gx + 17), 3, left ? -0.12f : 0.12f, -0.03f, 1600);
	}
	drawParticles(fb, now);
}

static void sceneMeter(GolemFrame fb, uint32_t now, uint32_t dt)
{
	(void)now;
	for(int v=0; v<7; v++)
	{
		float l = golemScreen_voiceLevel((uint8_t)v);
		if(l < 0) l = 0;
		if(l > 1) l = 1;
		// bars grow from the middle up and down
		const int h = (int)(sqrtf(l) * 8.f + 0.5f);
		const int x = 1 + v*14;
		rect(fb, x, 8 - h, 12, 2*h, 1);
		// peak caps fall slowly
		peaks[v] -= dt * 0.006f;
		if(h > peaks[v]) peaks[v] = (float)h;
		const int p = (int)(peaks[v] + 0.5f);
		if(p > 0) for(int i=0;i<12;i++) { px(fb, x+i, 7 - p, 1); px(fb, x+i, 8 + p, 1); }
		else for(int i=4;i<8;i++) { px(fb, x+i, 7, 1); px(fb, x+i, 8, 1); }	// a dash when silent
	}
	// beat pulse: the gaps flash on the beat
	if(tempoMs > 0 && (beatPos - floorf(beatPos)) < 0.12f)
		for(int v=0; v<6; v++) { px(fb, 14 + v*14, 7, 1); px(fb, 14 + v*14, 8, 1); }
}

static void sceneRoll(GolemFrame fb, uint32_t now)
{
	(void)now;
	const float stepF = beatPos * 4.f;
	const uint8_t step = (uint8_t)((int)floorf(stepF) & 15);
	if(step != rollLastStep)
	{
		// the playhead clears the next step one bar later
		const uint8_t ahead = (uint8_t)((step + 1) & 15);
		rollGrid[ahead] = 0;
		rollLastStep = step;
	}
	for(int s=0;s<16;s++)
	{
		const int x = 2 + s*6;
		if((s & 3) == 0) px(fb, x + 2, 0, 1);	// beat marks
		for(int v=0; v<7; v++)
			if(rollGrid[s] & (1u << v)) rect(fb, x, 1 + (6 - v)*2, 5, 2, 1);	// kick at the bottom
		px(fb, x + 2, 15, (s & 3) == 0);
	}
	// playhead
	const int hx = 2 + (int)((stepF - floorf(stepF / 16.f) * 16.f) * 6.f);
	for(int y=0;y<H;y++) pxXor(fb, hx, y);
}

//===================================================================================
// the flying saucer: beams the alien down when the screensaver starts, and up at the end
//===================================================================================
static const char* const saucer[4] = {
	"....###....",
	"..#######..",
	"###########",
	"..#######..",
};
static void drawSaucer(GolemFrame fb, int cx, int y, uint32_t now)
{
	sprite(fb, saucer, 11, 4, cx - 5, y, 0, 1);
	// running lights on the rim
	const int k = (int)((now / 80u) % 3u);
	for(int i=0;i<11;i++) if((i % 3) == k) px(fb, cx - 5 + i, y + 2, 0);
}
/** a cone of moving dots from the saucer down to the ground */
static void drawBeam(GolemFrame fb, int cx, int yTop, uint32_t now)
{
	const int scroll = (int)((now / 60u) & 1u);
	for(int y=yTop; y<H-1; y++)
	{
		const int w = 2 + (y - yTop) / 2;
		if(((y + scroll) & 1) == 0) { px(fb, cx - w, y, 1); px(fb, cx + w, y, 1); }
	}
}
static float lerpf(float a, float b, float t) { return a + (b - a) * (t < 0 ? 0 : (t > 1 ? 1 : t)); }
/** the alien standing at x, y, every other pixel only while it is being beamed */
static void drawBeamedAlien(GolemFrame fb, int x, int y, uint32_t now, int shimmer)
{
	GolemFrame tmp; memset(tmp, 0, sizeof tmp);
	sprite(tmp, golemStand, 9, 13, x, y, 0, 0);
	for(int r=0;r<2;r++) for(int c=0;c<W;c++)
	{
		uint8_t b = tmp[r][c];
		if(shimmer) b &= (uint8_t)(((c + (now / 50u)) & 1u) ? 0x55 : 0xAA);
		fb[r][c] |= b;
	}
}
static void drawGround(GolemFrame fb) { for(int x=0;x<W;x++) if((x & 3) == 0) px(fb, x, 15, 1); }

/** the start: the saucer flies in, beams the alien down, flies off */
static void sceneIntro(GolemFrame fb, uint32_t now, uint32_t t, const char* kit)
{
	drawGround(fb);
	drawName(fb, kit, 0, 0, now);
	const int cx = alienX + 4;
	if(t < 500)
	{
		drawSaucer(fb, (int)lerpf((float)(W + 8), (float)cx, t / 500.f), 0, now);
	}
	else if(t < 1400)
	{
		drawSaucer(fb, cx, 0, now);
		drawBeam(fb, cx, 4, now);
		const float k = (t - 500) / 900.f;
		drawBeamedAlien(fb, alienX, (int)lerpf(-9.f, 2.f, k * 1.25f), now, k < 0.85f);
	}
	else
	{
		const float k = (t - 1400) / 400.f;
		drawSaucer(fb, (int)lerpf((float)cx, (float)(W + 8), k), (int)lerpf(0.f, -4.f, k), now);
		drawBeamedAlien(fb, alienX, 2, now, 0);
	}
}

uint8_t golemScreen_renderOutro(uint32_t t, GolemFrame fb)
{
	memset(fb, 0, sizeof(GolemFrame));
	const uint32_t now = lastMs + t;
	drawGround(fb);
	drawName(fb, lastKit, 0, 0, now);
	const int cx = alienX + 4;
	if(t < 150)
	{
		drawSaucer(fb, cx, (int)lerpf(-4.f, 0.f, t / 150.f), now);
		drawBeamedAlien(fb, alienX, 2, now, 0);
	}
	else if(t < 550)
	{
		drawSaucer(fb, cx, 0, now);
		drawBeam(fb, cx, 4, now);
		drawBeamedAlien(fb, alienX, (int)lerpf(2.f, -12.f, (t - 150) / 400.f), now, 1);
	}
	else
	{
		drawSaucer(fb, (int)lerpf((float)cx, (float)(W + 8), (t - 550) / 150.f), 0, now);
	}
	return t < GOLEM_OUTRO_MS;
}

uint8_t golemScreen_render(uint32_t now, uint8_t setting, GolemFrame fb)
{
	memset(fb, 0, sizeof(GolemFrame));
	uint32_t dt = now - lastMs;
	if(dt > 200) dt = 200;
	lastMs = now;

	tempoMs = golemClock_periodMs();
	beatPos = golemClock_beatPos(now);

	char kit[9];
	golemScreen_kitName(kit);
	for(int i=7;i>=0 && kit[i]==' ';i--) kit[i] = 0;	// no trailing spaces
	// no slot number in front ("90-TECHN" -> "TECHN")
	{
		int k = 0;
		while(kit[k] >= '0' && kit[k] <= '9') k++;
		if(k > 0 && (kit[k] == '-' || kit[k] == ' ' || kit[k] == '_') && kit[k+1]) memmove(kit, kit + k + 1, strlen(kit + k + 1) + 1);
	}

	// idle: nothing played for a while
	const uint32_t lastHit = golemClock_lastHitMs();
	const int idle = (lastHit == 0) || (now - lastHit > IDLE_AFTER_MS);
	if(idle && !wasIdle) { idleSince = now; memset(particles, 0, sizeof particles); }
	if(!idle && wasIdle) { wakeUntil = now + 450; armsUpUntil = now + 300; sceneStartMs = now; memset(particles, 0, sizeof particles); }
	wasIdle = (uint8_t)idle;

	uint8_t scene;
	if(idle) scene = GOLEM_SCENE_IDLE;
	else switch(setting)
	{
	default:
	case GOLEM_SAVER_GOLEM: scene = GOLEM_SCENE_GOLEM; break;
	case GOLEM_SAVER_METER: scene = GOLEM_SCENE_METER; break;
	case GOLEM_SAVER_ROLL:  scene = tempoMs > 0 ? GOLEM_SCENE_ROLL : GOLEM_SCENE_GOLEM; break;
	case GOLEM_SAVER_ALL:
		if(tempoMs > 0) rotScene = (uint8_t)(((uint32_t)floorf(beatPos) / ROTATE_BEATS) % 3);
		else rotScene = (uint8_t)(((now - sceneStartMs) / ROTATE_MS) % 2);	// no drum roll without a tempo
		scene = rotScene;
		break;
	}

	// where the alien is, for the saucer
	alienX = (scene == GOLEM_SCENE_IDLE) ? ((((now / 60000u) & 1u) == 0) ? W - 22 + 6 : 2 + 6) : (int)golemX;
	memcpy(lastKit, kit, sizeof lastKit);

	if(introOn)
	{
		const uint32_t t = now - introStart;
		if(t < GOLEM_INTRO_MS)
		{
			evTail = evHead;	// hits wait until it has landed
			updateParticles(dt);
			sceneIntro(fb, now, t, kit);
			return GOLEM_SCENE_GOLEM;
		}
		introOn = 0;
		decodeTrigger(now, (int)strlen(kit));	// landed: the name decodes once
	}

	handleEvents(now, (uint8_t)scene);
	updateParticles(dt);

	switch(scene)
	{
	case GOLEM_SCENE_IDLE:  sceneIdle(fb, now, kit); break;
	case GOLEM_SCENE_METER: sceneMeter(fb, now, dt); break;
	case GOLEM_SCENE_ROLL:  sceneRoll(fb, now); break;
	default:                sceneGolem(fb, now, kit); break;
	}
	return scene;
}

//===================================================================================
// OLED driver (WS0010 graphic mode)
//===================================================================================
#ifndef GOLEM_SCREEN_PREVIEW
#include "stm32f7xx_hal.h"
#include "lcd.h"
#include "Soundengine/Soundengine.h"
#include "Soundengine/DSPAudio/DrumVoice.h"
#include "Soundengine/DSPAudio/Snare.h"
#include "Soundengine/DSPAudio/CymbalVoice.h"
#include "Soundengine/DSPAudio/HiHat.h"
#include "Preset/PresetManager.h"
#include "menu/menu.h"

uint8_t lcd_command_nonblock(uint8_t data);

// WS0010: "mode/power" command 0001 G/C PWR 1 1. G/C = 1: graphic mode.
#define OLED_MODE_GRAPHIC	0x1F
#define OLED_MODE_TEXT		0x17
#define OLED_HOME			0x02
// graphic mode: 0x40 | row (0/1) selects the 8-pixel row, 0x80 | x the column (0..99)
#define OLED_SET_ROW		0x40
#define OLED_SET_COLUMN		0x80

static GolemFrame frame, shown;
static uint8_t inGraphic = 0;
static uint8_t fullRefresh = 1;
static uint32_t nextFrameMs = 0;

// the bytes of the current transfer: commands and data
#define TX_MAX (2*(2 + W) + 1)
static uint8_t txByte[TX_MAX];
static uint8_t txIsCmd[TX_MAX];
static uint16_t txLen = 0, txPos = 0;

static void txAdd(uint8_t b, uint8_t cmd) { if(txLen < TX_MAX) { txByte[txLen] = b; txIsCmd[txLen] = cmd; txLen++; } }

/** send queued bytes for up to budgetUs, keeping the audio running. Returns 1 when all are sent */
static uint8_t txPump(uint32_t budgetUs)
{
	const uint32_t start = DWT->CYCCNT;
	const uint32_t budget = budgetUs * (HAL_RCC_GetHCLKFreq() / 1000000u);
	while(txPos < txLen)
	{
		const uint8_t done = txIsCmd[txPos] ? lcd_command_nonblock(txByte[txPos]) : lcd_data_nonBlock(txByte[txPos]);
		if(done) { txPos++; continue; }
		soundengine_process();
		if((DWT->CYCCNT - start) > budget) return 0;
	}
	txLen = txPos = 0;
	return 1;
}

static void sendFrame(void);
uint8_t golemScreen_service(uint8_t setting)
{
	if(!txPump(600)) return 0;
	const uint32_t now = HAL_GetTick();

	if(!inGraphic)
	{
		inGraphic = 1;
		fullRefresh = 1;
		golemScreen_start(now);
		txAdd(OLED_MODE_GRAPHIC, 1);
		return 0;
	}
	if((int32_t)(now - nextFrameMs) < 0) return 1;
	nextFrameMs = now + 33;	// about 30 frames per second

	golemScreen_render(now, setting, frame);
	sendFrame();
	return 1;
}

/** queue the changed columns of each row of frame */
static void sendFrame(void)
{
	for(uint8_t r=0; r<2; r++)
	{
		int x0 = 0, x1 = W - 1;
		if(!fullRefresh)
		{
			while(x0 < W && frame[r][x0] == shown[r][x0]) x0++;
			if(x0 == W) continue;
			while(frame[r][x1] == shown[r][x1]) x1--;
		}
		txAdd((uint8_t)(OLED_SET_ROW | r), 1);
		txAdd((uint8_t)(OLED_SET_COLUMN | x0), 1);
		for(int x=x0; x<=x1; x++) { txAdd(frame[r][x], 0); shown[r][x] = frame[r][x]; }
	}
	fullRefresh = 0;
}

uint8_t golemScreen_leave(void)
{
	// finish the bytes in flight: the LCD bus is mid-byte otherwise
	while(!txPump(2000)) {}
	if(inGraphic)
	{
		// the saucer beams the alien up (GOLEM_OUTRO_MS), then back to the menu
		// timed with the cycle counter: this runs from the main loop, outside the menu's timing
		const uint32_t perMs = HAL_RCC_GetHCLKFreq() / 1000u;
		const uint32_t c0 = DWT->CYCCNT;
		uint32_t t;
		while((t = (DWT->CYCCNT - c0) / perMs) < GOLEM_OUTRO_MS)
		{
			golemScreen_renderOutro(t, frame);
			sendFrame();
			while(!txPump(2000)) {}
			while((DWT->CYCCNT - c0) / perMs < t + 30u) soundengine_process();
		}
		txAdd(OLED_MODE_TEXT, 1);
		txAdd(OLED_HOME, 1);	// cursor home, no display shift
		inGraphic = 0;
		while(!txPump(2000)) {}
		// "home" takes up to about 1.5 ms
		const uint32_t start = DWT->CYCCNT, wait = 2000u * (HAL_RCC_GetHCLKFreq() / 1000000u);
		while((DWT->CYCCNT - start) < wait) soundengine_process();
	}
	return 1;
}

float golemScreen_voiceLevel(uint8_t v)
{
	switch(v)
	{
	case 0: case 1: case 2: return (float)voiceArray[v].ampFilterInput * voiceArray[v].vol;
	case 3: return snareVoice.egValueOscVol * snareVoice.vol;
	case 4: return cymbalVoice.egValueOscVol * cymbalVoice.vol;
	case 5: return hatVoice.egValueOscVol * hatVoice.vol;
	case 6: return hatVoice2.egValueOscVol * hatVoice2.vol;
	default: return 0;
	}
}

void golemScreen_kitName(char name[9])
{
	const uint8_t kit = menu_loadedPresetNr[CURRENT_KIT];
	memcpy(name, kit < NUM_KIT_SLOTS ? savefileNames[kit][KIT_NAMES] : "        ", 8);
	name[8] = 0;
	for(int i=0;i<8;i++) if(name[i] == 0) name[i] = ' ';
}
#endif
