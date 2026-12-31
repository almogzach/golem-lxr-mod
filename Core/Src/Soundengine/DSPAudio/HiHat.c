/*
 * HiHat.c
 *
 *  Created on: 18.04.2012
 *
 * Copyright (C) 2012-2026 Erica Synths
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * This file is part of the LXR firmware. It is licensed under the GNU General
 * Public License version 3, with the additional permission and terms in
 * NOTICE.md. See LICENSE and NOTICE.md in the root of the repository.
 */



#include <math.h>
#include "Soundengine/DSPAudio/UserSamples.h"
#include <Soundengine/TriggerProcessor.h>
#include "Soundengine/DSPAudio/HiHat.h"
#include "Soundengine/DSPAudio/squareRootLut.h"
#include "Soundengine/DSPAudio/modulationNode.h"
#include "Soundengine/MIDI/MidiVoiceControl.h"
#include "IO/adcPots.h"
#include "Soundengine/FxBus.h"

INDTCMZ HiHatVoice hatVoice;
// GOLEM 2: the open hi-hat (voice 7) is a separate voice with its own sound
INDTCMZ HiHatVoice hatVoice2;
uint8_t hatVoice2_choke = 1;

/** decay step per block used when the closed hat chokes the open hat (~4 ms fade) */
#define HIHAT_CHOKE_DECAY (1.0/12.0)

//---------------------------------------------------
void HiHat_setPan(const uint8_t pan)
{
	//hatVoice.panL = squareRootLut[127-pan];
	//hatVoice.panR = squareRootLut[pan];
	hatVoice.pan = pan;
}
//---------------------------------------------------
void HiHat2_setPan(const uint8_t pan)
{
	hatVoice2.pan = pan;
}
//---------------------------------------------------
static void hh_init(HiHatVoice* h)
{
	SnapEg_init(&h->snapEg);
	h->pan = 0;
	h->vol = 0.8f;
	h->cvFreq = 0.5f;

	h->decayClosed = 0.002f;
	h->decayOpen = 0.002f;

	transient_init(&h->transGen);

	h->fmModAmount1 = 0.5f;
	h->fmModAmount2 = 0.5f;
	h->veloPitchAmount = 0.f;
	h->veloPitch = 1.f;

	setDistortionShape(&h->distortion, 0.f);

	h->modOsc.freq = 440;
	h->modOsc.waveform = SINE;
	h->modOsc.fmMod = 0;
	h->modOsc.midiFreq = 70<<8 | 64 ;
	h->modOsc.pitchMod = 1.0f;
	h->modOsc.modNodeValue = 1;
	h->modOsc.cvFreq = -1.f;

	h->modOsc2.freq = 440;
	h->modOsc2.waveform = NOISE;//SINE;
	h->modOsc2.fmMod = 0;
	h->modOsc2.midiFreq = 70<<8 | 64;
	h->modOsc2.pitchMod = 1.0f;
	h->modOsc2.modNodeValue = 1;
	h->modOsc2.cvFreq = -1.f;

	h->osc.freq = 440;
	h->osc.waveform = 1;
	h->osc.fmMod = 1;
	h->osc.midiFreq = 70<<8 | 64;
	h->osc.pitchMod = 1.0f;
	h->osc.modNodeValue = 1;
	h->osc.cvFreq = -1.f;

	h->volumeMod = 1;

	slopeEg2_init(&h->oscVolEg);

	SVF_init(&h->filter);

	lfo_init(&h->lfo);
}
//---------------------------------------------------
void HiHat_init()
{
	hh_init(&hatVoice);
	hh_init(&hatVoice2);
	hatVoice.osc.sampleVoice = hatVoice.modOsc.sampleVoice = hatVoice.modOsc2.sampleVoice = 5;
	hatVoice2.osc.sampleVoice = hatVoice2.modOsc.sampleVoice = hatVoice2.modOsc2.sampleVoice = 6;
	hatVoice2.isOpen = 1;
	hatVoice2_choke = 1;
}

//---------------------------------------------------
static void hh_updatePan(HiHatVoice* h)
{
	h->triggeredPanL = sqrtf((127-h->pan)/127.f);
	h->triggeredPanR = sqrtf(h->pan/127.f);
}
void HiHat_updatePan()
{
	hh_updatePan(&hatVoice);
}
//---------------------------------------------------
void HiHat_setCv1VOct(float oct)
{
	// GOLEM 2: the CV pitch input of voice 6 tunes both hats, which are played as a pair
	HiHatVoice* hats[2] = {&hatVoice, &hatVoice2};
	for(uint8_t i=0;i<2;i++)
	{
		hats[i]->osc.cvFreq		= oct;		// the main fm oscillator
		hats[i]->modOsc.cvFreq	= oct;		// the mod osc
		hats[i]->modOsc2.cvFreq	= oct;		// the mod osc
		hats[i]->transGen.cvFreq = oct;
	}
}
//---------------------------------------------------
static void hh_trigger(HiHatVoice* h, uint8_t vel, uint8_t isOpen, const uint8_t note)
{
	h->velocity = vel/127.f;
	// GOLEM 2: like a real hat, softer hits sound lower (amount 1 = 12 semitones at velocity 0)
	h->veloPitch = exp2f(-h->veloPitchAmount * (1.f - h->velocity));

	float offset = 1;
	if(h->transGen.waveform==1) //offset mode
	{
		offset -= h->transGen.volume;
	}
	if(h->osc.waveform == SINE)
		h->osc.phase = (0x3ff<<20)*offset;//voiceArray[voiceNr].osc.startPhase ;
	else if(h->osc.waveform > SINE && h->osc.waveform <= REC)
		h->osc.phase = (0xff<<22)*offset;
	else
		h->osc.phase = 0;

	h->modOsc.phase = 0;
	h->modOsc2.phase = 0;
	userSamples_retrigger(&h->osc);		// GOLEM 2
	userSamples_retrigger(&h->modOsc);
	userSamples_retrigger(&h->modOsc2);

	osc_setBaseNote(&h->osc,note);
	osc_setBaseNote(&h->modOsc,note);
	osc_setBaseNote(&h->modOsc2,note);

	h->isOpen = isOpen;
	h->oscVolEg.decay = isOpen?h->decayOpen:h->decayClosed;

	slopeEg2_trigger(&h->oscVolEg);
	h->velo = vel/127.f;
	transient_trigger(&h->transGen);

	SnapEg_trigger(&h->snapEg);

	hh_updatePan(h);
}
//---------------------------------------------------
// GOLEM 2: quick fade-out of the open hat when the closed hat chokes it
static void hh_choke(HiHatVoice* h)
{
	if(h->oscVolEg.state == EG_STOPPED) return;
	h->oscVolEg.state = EG_D;
	if(h->oscVolEg.decay < HIHAT_CHOKE_DECAY)
	{
		h->oscVolEg.decay = HIHAT_CHOKE_DECAY;
	}
}
//---------------------------------------------------
void HiHat_trigger( uint8_t vel, uint8_t isOpen, const uint8_t note)
{
	lfo_retrigger(5);

	if(isOpen)
	{
		// voice 7: open hat
		hh_trigger(&hatVoice2, vel, 1, note);
	}
	else
	{
		// voice 6: closed hat, optionally choking the open hat
		if(hatVoice2_choke)
		{
			hh_choke(&hatVoice2);
		}
		hh_trigger(&hatVoice, vel, 0, note);
	}
}
//---------------------------------------------------
IN_ITCM_RAM static void hh_calcAsync(HiHatVoice* h)
{
	//calc the osc  vol eg
	h->egValueOscVol = slopeEg2_calc(&h->oscVolEg);

	//calc snap EG if transient sample 0 is activated
	if(h->transGen.waveform == 0)
	{
		const float snapVal = SnapEg_calc(&h->snapEg, h->transGen.pitch);
		h->osc.pitchMod = (1 + snapVal*h->transGen.volume) * h->veloPitch;
	}
	else
	{
		h->osc.pitchMod = h->veloPitch;
	}
	h->modOsc.pitchMod = h->veloPitch;
	h->modOsc2.pitchMod = h->veloPitch;

	osc_setFreq(&h->osc);
	osc_setFreq(&h->modOsc);
	osc_setFreq(&h->modOsc2);
}
IN_ITCM_RAM void HiHat_calcAsync( )
{
	hh_calcAsync(&hatVoice);
	hh_calcAsync(&hatVoice2);
}
//---------------------------------------------------
static void hh_calcSyncBlock(HiHatVoice* h, int16_t* buf, const uint8_t size)
{
	//2 buffers for the mod oscs
	int16_t mod1[size],mod2[size];
	//calc next mod osc samples, scaled with mod amount
	calcNextOscSampleBlock(&h->modOsc,mod1,size, h->fmModAmount1, h->pwm);
	calcNextOscSampleBlock(&h->modOsc2,mod2,size,  h->fmModAmount2, h->pwm);

	//combine both mod oscs to 1 modulation signal
	bufferTool_addBuffersSaturating(mod1,mod2,size);

	calcNextOscSampleFmBlock(&h->osc,mod1,buf,size,0.5f, h->pwm) ;

#if USE_REVERB
	if(fxBus.fxType != FX_REVERB)
	{
#endif
		SVF_calcBlockZDF(&h->filter,h->filterType,buf,size);

#if USE_REVERB
	}
	else
	{
		SVF_calcBlockCheapZDF(&h->filter,h->filterType,buf,size);
	}
#endif
	//calc transient sample
	transient_calcBlock(&h->transGen,mod1,size);

	if(h->volumeMod)
	{
		h->combinedVolume = h->vol * h->velo * h->egValueOscVol;
	}
	else
	{
		h->combinedVolume = h->vol * h->egValueOscVol;
	}

	int32_t* x = (int32_t*)buf;
	int32_t* y = (int32_t*)mod1;

	//add transient to buffer
	for(uint8_t i=0;i<size/2;i++)
	{
		x[i] = __QADD16(x[i],y[i]);
	}

	for(uint8_t j=0;j<size;j++)
	{
		//add volume
		buf[j] *=  h->combinedVolume;
	}

	calcDistBlock(&h->distortion,buf,size);
}
//---------------------------------------------------
void HiHat_calcSyncBlock(int16_t* buf, const uint8_t size)
{
	hh_calcSyncBlock(&hatVoice, buf, size);
}
//---------------------------------------------------
void HiHat2_calcSyncBlock(int16_t* buf, const uint8_t size)
{
	hh_calcSyncBlock(&hatVoice2, buf, size);
}
//---------------------------------------------------
