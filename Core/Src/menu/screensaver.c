/*
 * screensaver.c
 *
 * Created: 25.01.2013 17:08:02
 *  Author: Julian
 *
 * GOLEM 2: the screensaver shows animations in the OLED's graphic mode (menu/golemScreen.c):
 * the golem, a beat meter and a drum roll, or all of them in turn. The global screensaver
 * setting picks the scene (0 = off), the screensaver time setting picks the timeout.
 * The stock firmware's dot animation was removed.
 *
 * Copyright (C) 2012-2026 Erica Synths
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * This file is part of the LXR firmware. It is licensed under the GNU General
 * Public License version 3, with the additional permission and terms in
 * NOTICE.md. See LICENSE and NOTICE.md in the root of the repository.
 */ 
//to expand the lifetime of OLED displays, we need a timeout var to go to
//screensaver mode if the controls are not touched for a while
#include "lcd.h"
#include "menu/screensaver.h"
#include "menu/golemScreen.h"

#include "menu/menu.h"
#include "Soundengine/Soundengine.h"

//stuff for activation logic
volatile uint32_t screensaver_timer = 0;	// [ms], counted in SysTick
volatile uint8_t screensaver_Active=0;

extern uint8_t display_refresh_state;	// menu.c: 0 = no text transfer running

// GOLEM 2: timeouts of the screensaver time setting (PAR_QUANTISATION), see saverTimeNames
static const uint32_t screensaver_timeoutMs[6] = {2*60000u, 5*60000u, 10*60000u, 10000u, 30000u, 60000u};

static uint32_t screensaver_getTimeout(void)
{
	const uint8_t i = activeParameters[PAR_QUANTISATION];
	return screensaver_timeoutMs[i < 6 ? i : 0];
}
//------------------------------------------------------------------
void screensaver_touch()
{
	screensaver_timer = 0;

	if(screensaver_Active)
	{
#if USE_INTERRUPT_ONLY_DURING_SAVE_PROJ
		HAL_TIM_Base_Start_IT(&htim2);	//calc sample interrupt - prio 1
#endif
		golemScreen_leave();	// back to character mode (keeps the audio running)

#if USE_INTERRUPT_ONLY_DURING_SAVE_PROJ
		HAL_TIM_Base_Stop_IT(&htim2);	//calc sample interrupt - prio 1
#endif
		screensaver_Active = 0;
		menu_repaintAll();
	}	
}
//------------------------------------------------------------------
uint8_t screensaver_process()
{
	// wait until the menu's text transfer is done before the screensaver takes the display
	if(display_refresh_state != 0) return 0;
	return golemScreen_service(activeParameters[PAR_SCREENSAVER_ON_OFF]);
}
//------------------------------------------------------------------
void screensaver_check()
{
	const uint8_t setting = activeParameters[PAR_SCREENSAVER_ON_OFF];
	if(setting != GOLEM_SAVER_OFF && setting < GOLEM_SAVER_NUM)
	{
		if( (!screensaver_Active) )
		{
			if(screensaver_timer >= screensaver_getTimeout())
			{
				screensaver_Active = 1;	
			}
		}
		else
		{
			screensaver_process();
		}	
	}
	else if(screensaver_Active)
	{
		screensaver_touch();
	}
};
//------------------------------------------------------------------
