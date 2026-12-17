/*
 * GolemParams.c
 *
 * GOLEM 2: kit parameters above 255 (open hi-hat voice 7 and the per voice FX send).
 * The value conversions are the same as for the voice 6 parameters in midiParser_ccHandler().
 *
 * Copyright (C) 2012-2026 Erica Synths
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * This file is part of the LXR firmware. It is licensed under the GNU General
 * Public License version 3, with the additional permission and terms in
 * NOTICE.md. See LICENSE and NOTICE.md in the root of the repository.
 */

#include "Parameters.h"
#include "Soundengine/GolemParams.h"
#include "Soundengine/globals.h"
#include "Soundengine/config.h"
#include "Soundengine/DSPAudio/HiHat.h"
#include "Soundengine/DSPAudio/mixer.h"
#include "Soundengine/MIDI/valueShaper.h"
#include "Soundengine/DSPAudio/UserSamples.h"

//-----------------------------------------------------------------------------------
uint8_t golem_isGolemParam(uint16_t paramNr)
{
	return (paramNr >= GOLEM_FIRST_PARAM) && (paramNr <= GOLEM_LAST_PARAM);
}
//-----------------------------------------------------------------------------------
uint8_t golem_isMorphExcluded(uint16_t paramNr)
{
	return (paramNr == PAR_HH7_VALID) || (paramNr == PAR_HH7_AUDIO_OUT) || (paramNr == PAR_HH7_CHOKE);
}
//-----------------------------------------------------------------------------------
uint8_t golem_sampleVoiceForParam(uint16_t paramNr)
{
	switch(paramNr)
	{
	case PAR_OSC_WAVE_DRUM1: case PAR_MOD_WAVE_DRUM1:					return 0;
	case PAR_OSC_WAVE_DRUM2: case PAR_MOD_WAVE_DRUM2:					return 1;
	case PAR_OSC_WAVE_DRUM3: case PAR_MOD_WAVE_DRUM3:					return 2;
	case PAR_OSC_WAVE_SNARE:											return 3;
	case PAR_WAVE1_CYM: case PAR_WAVE2_CYM: case PAR_WAVE3_CYM:			return 4;
	case PAR_WAVE1_HH: case PAR_WAVE2_HH: case PAR_WAVE3_HH:			return 5;
	case PAR_HH7_WAVE1: case PAR_HH7_WAVE2: case PAR_HH7_WAVE3:			return 6;
	default:															return 0xff;
	}
}
//-----------------------------------------------------------------------------------
void golem_setParam(uint16_t paramNr, uint8_t itg)
{
	const float flt = itg/127.f;
	HiHatVoice* const h = &hatVoice2;

	switch(paramNr)
	{
	case PAR_HH7_COARSE:
		h->osc.midiFreq &= 0x00ff;
		h->osc.midiFreq |= itg << 8;
		osc_recalcFreq(&h->osc);
		break;
	case PAR_HH7_FINE:
		h->osc.midiFreq &= 0xff00;
		h->osc.midiFreq |= itg;
		osc_recalcFreq(&h->osc);
		break;
	case PAR_HH7_WAVE1:			h->osc.waveform = itg;								break;
	case PAR_HH7_PWM:			h->pwm = flt;										break;
	case PAR_HH7_ATTACK:		slopeEg2_setAttack(&h->oscVolEg,itg,0);				break;
	case PAR_HH7_DECAY:			h->decayOpen = slopeEg2_calcDecay(itg);				break;
	case PAR_HH7_SLOPE:			slopeEg2_setSlope(&h->oscVolEg,itg);				break;
	case PAR_HH7_VOLUME_MOD:	h->volumeMod = itg != 0;							break;
	case PAR_HH7_MOD_OSC_F1:
		h->modOsc.midiFreq &= 0x00ff;
		h->modOsc.midiFreq |= itg << 8;
		osc_recalcFreq(&h->modOsc);
		break;
	case PAR_HH7_MOD_OSC_F2:
		h->modOsc2.midiFreq &= 0x00ff;
		h->modOsc2.midiFreq |= itg << 8;
		osc_recalcFreq(&h->modOsc2);
		break;
	case PAR_HH7_MOD_OSC_GAIN1:	h->fmModAmount1 = flt;								break;
	case PAR_HH7_MOD_OSC_GAIN2:	h->fmModAmount2 = flt;								break;
	case PAR_HH7_WAVE2:			h->modOsc.waveform = itg;							break;
	case PAR_HH7_WAVE3:			h->modOsc2.waveform = itg;							break;
	case PAR_HH7_TRANS_WAVE:	transient_setWaveform(&h->transGen, itg);			break;
	case PAR_HH7_TRANS_VOL:		h->transGen.volume = flt;							break;
	case PAR_HH7_TRANS_FREQ:	h->transGen.pitch = 1.f + ((itg/33.9f)-0.75f);		break;
	case PAR_HH7_FILTER_FREQ:	SVF_directSetFilterValue(&h->filter,valueShaperF2F(flt,FILTER_SHAPER));	break;
	case PAR_HH7_RESO:			SVF_setReso(&h->filter, flt);						break;
	case PAR_HH7_FILTER_TYPE:	h->filterType = itg+1;								break;
	case PAR_HH7_FILTER_DRIVE:
#if UNIT_GAIN_DRIVE
		h->filter.drive = (itg/127.f);
#else
		SVF_setDrive(&h->filter, flt);
#endif
		break;
	case PAR_HH7_VOL:			h->vol = flt;										break;
	case PAR_HH7_PAN:			HiHat2_setPan(itg);									break;
	case PAR_HH7_DECIMATION:	mixer_decimation_rate7 = valueShaperF2F(flt,-0.7f);	break;
	case PAR_HH7_DISTORTION:	setDistortionShape(&h->distortion,flt);				break;
	case PAR_HH7_AUDIO_OUT:		mixer_audioRouting7 = itg;							break;
	case PAR_HH7_CHOKE:			hatVoice2_choke = itg != 0;							break;

	case PAR_FX_SEND1:
	case PAR_FX_SEND2:
	case PAR_FX_SEND3:
	case PAR_FX_SEND4:
	case PAR_FX_SEND5:
	case PAR_FX_SEND6:
	case PAR_FX_SEND7:
		mixer_fxSend[paramNr - PAR_FX_SEND1] = flt;
		break;

	case PAR_SMP_START1: case PAR_SMP_START2: case PAR_SMP_START3: case PAR_SMP_START4:
	case PAR_SMP_START5: case PAR_SMP_START6: case PAR_SMP_START7:
		userSamples_setStart((uint8_t)(paramNr - PAR_SMP_START1), flt);
		break;

	case PAR_SMP_LEN1: case PAR_SMP_LEN2: case PAR_SMP_LEN3: case PAR_SMP_LEN4:
	case PAR_SMP_LEN5: case PAR_SMP_LEN6: case PAR_SMP_LEN7:
		userSamples_setLength((uint8_t)(paramNr - PAR_SMP_LEN1), flt);
		break;

	case PAR_HH6_VEL_PITCH:		hatVoice.veloPitchAmount = flt;						break;
	case PAR_HH7_VEL_PITCH:		hatVoice2.veloPitchAmount = flt;					break;

	default:
		break;
	}
}
//-----------------------------------------------------------------------------------
// voice 7 setting <- voice 6 setting, used to upgrade kits saved before voice 7 existed
static const uint16_t hihat7FromVoice6[][2] =
{
	{PAR_HH7_COARSE,		PAR_COARSE6},
	{PAR_HH7_FINE,			PAR_FINE6},
	{PAR_HH7_WAVE1,			PAR_WAVE1_HH},
	{PAR_HH7_PWM,			PAR_PWM_6},
	{PAR_HH7_ATTACK,		PAR_VELOA6},
	{PAR_HH7_DECAY,			PAR_VELOD6_OPEN},
	{PAR_HH7_SLOPE,			PAR_VOL_SLOPE6},
	{PAR_HH7_VOLUME_MOD,	PAR_VOLUME_MOD_ON_OFF6},
	{PAR_HH7_MOD_OSC_F1,	PAR_MOD_OSC_F1},
	{PAR_HH7_MOD_OSC_F2,	PAR_MOD_OSC_F2},
	{PAR_HH7_MOD_OSC_GAIN1,	PAR_MOD_OSC_GAIN1},
	{PAR_HH7_MOD_OSC_GAIN2,	PAR_MOD_OSC_GAIN2},
	{PAR_HH7_WAVE2,			PAR_WAVE2_HH},
	{PAR_HH7_WAVE3,			PAR_WAVE3_HH},
	{PAR_HH7_TRANS_WAVE,	PAR_TRANS6_WAVE},
	{PAR_HH7_TRANS_VOL,		PAR_TRANS6_VOL},
	{PAR_HH7_TRANS_FREQ,	PAR_TRANS6_FREQ},
	{PAR_HH7_FILTER_FREQ,	PAR_FILTER_FREQ_6},
	{PAR_HH7_RESO,			PAR_RESO_6},
	{PAR_HH7_FILTER_TYPE,	PAR_FILTER_TYPE_6},
	{PAR_HH7_FILTER_DRIVE,	PAR_FILTER_DRIVE_6},
	{PAR_HH7_VOL,			PAR_VOL6},
	{PAR_HH7_PAN,			PAR_PAN6},
	{PAR_HH7_DECIMATION,	PAR_VOICE_DECIMATION6},
	{PAR_HH7_DISTORTION,	PAR_HAT_DISTORTION},
	{PAR_HH7_AUDIO_OUT,		PAR_AUDIO_OUT6},
};
//-----------------------------------------------------------------------------------
void golem_upgradeKit(uint8_t* params)
{
	if(params[PAR_HH7_VALID] == GOLEM_KIT_MARKER) return;

	if(params[PAR_HH7_VALID] != GOLEM_KIT_MARKER_V1)
	{
		// Kit from the official firmware (or from Golem 1, which used these bytes for other
		// settings): start voice 7 as a copy of the old shared hat and switch the sends off
		for(uint8_t i=0; i<sizeof(hihat7FromVoice6)/sizeof(hihat7FromVoice6[0]); i++)
		{
			params[hihat7FromVoice6[i][0]] = params[hihat7FromVoice6[i][1]];
		}
		params[PAR_HH7_CHOKE] = 1;
		for(uint16_t p = PAR_FX_SEND1; p <= PAR_FX_SEND7; p++)
		{
			params[p] = 0;
		}
	}
	// added after the first GOLEM 2 builds: whole samples, no hat velocity pitch
	for(uint8_t v=0; v<7; v++)
	{
		params[PAR_SMP_START1 + v] = 0;
		params[PAR_SMP_LEN1 + v] = 127;
	}
	params[PAR_HH6_VEL_PITCH] = 0;
	params[PAR_HH7_VEL_PITCH] = 0;
	params[PAR_HH7_VALID] = GOLEM_KIT_MARKER;
}
//-----------------------------------------------------------------------------------
void golem_applyKitParams(uint8_t* params)
{
	golem_upgradeKit(params);
	for(uint16_t p = GOLEM_FIRST_PARAM; p <= GOLEM_LAST_PARAM; p++)
	{
		golem_setParam(p, params[p]);
	}
}
