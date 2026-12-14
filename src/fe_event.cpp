/*
 *
 *  Attract-Mode frontend
 *  Copyright (C) 2013-2026 Andrew Mickelson
 *
 *  This file is part of Attract-Mode.
 *
 *  Attract-Mode is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  Attract-Mode is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with Attract-Mode.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#include "fe_event.hpp"
#include "fe_base.hpp"

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <iostream>

namespace
{
	//
	// Table of the SDL keycode corresponding to each FeKey::Code.
	// This table MUST be kept in the same order as enum FeKey::Code (which
	// is the same order as FeInputSingle::keyStrings[])
	//
	const SDL_Keycode g_key_table[ FeKey::KeyCount ] =
	{
		SDLK_A, SDLK_B, SDLK_C, SDLK_D, SDLK_E, SDLK_F, SDLK_G, SDLK_H, SDLK_I,
		SDLK_J, SDLK_K, SDLK_L, SDLK_M, SDLK_N, SDLK_O, SDLK_P, SDLK_Q, SDLK_R,
		SDLK_S, SDLK_T, SDLK_U, SDLK_V, SDLK_W, SDLK_X, SDLK_Y, SDLK_Z,
		SDLK_0, SDLK_1, SDLK_2, SDLK_3, SDLK_4, SDLK_5, SDLK_6, SDLK_7, SDLK_8, SDLK_9,
		SDLK_ESCAPE,
		SDLK_LCTRL, SDLK_LSHIFT, SDLK_LALT, SDLK_LGUI,
		SDLK_RCTRL, SDLK_RSHIFT, SDLK_RALT, SDLK_RGUI,
		SDLK_MENU,
		SDLK_LEFTBRACKET, SDLK_RIGHTBRACKET, SDLK_SEMICOLON, SDLK_COMMA,
		SDLK_PERIOD, SDLK_APOSTROPHE, SDLK_SLASH, SDLK_BACKSLASH, SDLK_GRAVE,
		SDLK_EQUALS, SDLK_MINUS, SDLK_SPACE, SDLK_RETURN, SDLK_BACKSPACE, SDLK_TAB,
		SDLK_PAGEUP, SDLK_PAGEDOWN, SDLK_END, SDLK_HOME, SDLK_INSERT, SDLK_DELETE,
		SDLK_KP_PLUS, SDLK_KP_MINUS, SDLK_KP_MULTIPLY, SDLK_KP_DIVIDE,
		SDLK_LEFT, SDLK_RIGHT, SDLK_UP, SDLK_DOWN,
		SDLK_KP_0, SDLK_KP_1, SDLK_KP_2, SDLK_KP_3, SDLK_KP_4,
		SDLK_KP_5, SDLK_KP_6, SDLK_KP_7, SDLK_KP_8, SDLK_KP_9,
		SDLK_F1, SDLK_F2, SDLK_F3, SDLK_F4, SDLK_F5, SDLK_F6, SDLK_F7, SDLK_F8,
		SDLK_F9, SDLK_F10, SDLK_F11, SDLK_F12, SDLK_F13, SDLK_F14, SDLK_F15,
		SDLK_PAUSE
	};

	static_assert( FeKey::Pause == 100, "FeKey::Code must stay aligned with FeInputSingle::keyStrings[]" );
	static_assert( FeKey::KeyCount == 101, "FeKey::Code must stay aligned with FeInputSingle::keyStrings[]" );

	//
	// SDL enumerates the axes of a joystick in the order of the Linux evdev
	// ABS_* codes: X, Y, Z, RX, RY, RZ.  SFML mapped those same evdev codes
	// onto the following axes, so we translate the SDL axis index the same
	// way to keep the axis names written to attract.cfg meaningful.
	//
	const int g_sdl_axis_to_fe[] =
	{
		FeJoystick::X, FeJoystick::Y, FeJoystick::Z,
		FeJoystick::U, FeJoystick::V, FeJoystick::R
	};
	const int g_sdl_axis_count = (int)( sizeof( g_sdl_axis_to_fe ) / sizeof( g_sdl_axis_to_fe[0] ) );

	// Same threshold SFML was configured with: report moves >= 1.0 in same direction,
	// with slightly wider reversal hysteresis to suppress analog noise while never
	// dropping rest/endpoint transitions (0.f, -100.f, +100.f).
	const float JOY_AXIS_REPORT_THRESHOLD = 1.0f;
	const float JOY_AXIS_REVERSAL_HYSTERESIS = 2.0f;

	float normalize_axis( int16_t raw )
	{
		if ( raw == 0 )
			return 0.f;
		if ( raw <= -32767 )
			return -100.f;
		if ( raw >= 32767 )
			return 100.f;

		float v = static_cast<float>( raw ) * 100.f / 32767.f;
		return std::max( -100.f, std::min( 100.f, v ) );
	}

	bool is_axis_endpoint( float pos )
	{
		return ( pos == 0.f ) || ( pos == -100.f ) || ( pos == 100.f );
	}

	struct JoySlot
	{
		JoySlot() : joy( NULL ), id( 0 )
		{
			for ( int i=0; i < FeJoystick::AxisCount; i++ )
			{
				last[i] = 0.f;
				last_dir[i] = 0;
			}
		}

		SDL_Joystick *joy;
		SDL_JoystickID id;
		std::string name;
		float last[ FeJoystick::AxisCount ];
		int last_dir[ FeJoystick::AxisCount ];
	};

	JoySlot g_slots[ FeJoystick::Count ];

	void sync_slot_state( JoySlot &slot, bool use_initial_state )
	{
		for ( int i=0; i < FeJoystick::AxisCount; i++ )
		{
			slot.last[i] = 0.f;
			slot.last_dir[i] = 0;
		}

		if ( !slot.joy )
			return;

		int num_axes = SDL_GetNumJoystickAxes( slot.joy );
		int limit = std::min( num_axes, g_sdl_axis_count );
		for ( int i=0; i < limit; i++ )
		{
			Sint16 raw = 0;
			if ( !use_initial_state || !SDL_GetJoystickAxisInitialState( slot.joy, i, &raw ) )
				raw = SDL_GetJoystickAxis( slot.joy, i );

			slot.last[ g_sdl_axis_to_fe[i] ] = normalize_axis( raw );
		}

		if ( SDL_GetNumJoystickHats( slot.joy ) > 0 )
		{
			Uint8 hat = SDL_GetJoystickHat( slot.joy, 0 );
			slot.last[ FeJoystick::PovX ] = ( hat & SDL_HAT_RIGHT ) ? 100.f
				: (( hat & SDL_HAT_LEFT ) ? -100.f : 0.f );
			slot.last[ FeJoystick::PovY ] = ( hat & SDL_HAT_DOWN ) ? 100.f
				: (( hat & SDL_HAT_UP ) ? -100.f : 0.f );
		}
	}

	int find_slot( uint32_t instance_id )
	{
		for ( unsigned int i=0; i < FeJoystick::Count; i++ )
		{
			if ( g_slots[i].joy && ( g_slots[i].id == instance_id ) )
				return (int)i;
		}

		return -1;
	}
}

FeKey::Code FeKey::from_sdl_keycode( uint32_t sdl_keycode )
{
	// SFML reported the numpad Enter key as Return
	if ( sdl_keycode == SDLK_KP_ENTER )
		return Return;

	for ( int i=0; i < KeyCount; i++ )
	{
		if ( g_key_table[i] == sdl_keycode )
			return (Code)i;
	}

	return Unknown;
}

uint32_t FeKey::to_sdl_keycode( int code )
{
	if (( code < 0 ) || ( code >= KeyCount ))
		return SDLK_UNKNOWN;

	return g_key_table[ code ];
}

bool FeKeyboard::isKeyPressed( int key_code )
{
	SDL_Keycode k = FeKey::to_sdl_keycode( key_code );
	if ( k == SDLK_UNKNOWN )
		return false;

	SDL_Scancode sc = SDL_GetScancodeFromKey( k, NULL );
	if ( sc == SDL_SCANCODE_UNKNOWN )
		return false;

	int numkeys = 0;
	const bool *state = SDL_GetKeyboardState( &numkeys );

	return ( state && ( (int)sc < numkeys ) && state[ sc ] );
}

bool FeMouse::isButtonPressed( int button )
{
	SDL_MouseButtonFlags flags = SDL_GetMouseState( NULL, NULL );

	switch ( button )
	{
	case Left:		return ( flags & SDL_BUTTON_LMASK ) != 0;
	case Right:		return ( flags & SDL_BUTTON_RMASK ) != 0;
	case Middle:	return ( flags & SDL_BUTTON_MMASK ) != 0;
	case XButton1:	return ( flags & SDL_BUTTON_X1MASK ) != 0;
	case XButton2:	return ( flags & SDL_BUTTON_X2MASK ) != 0;
	default:		return false;
	}
}

FeVector2i FeMouse::getPosition()
{
	float x=0.f, y=0.f;
	SDL_GetMouseState( &x, &y );
	return FeVector2i( (int)x, (int)y );
}

bool FeTouch::isDown()
{
	bool retval=false;
	int dev_count=0;
	SDL_TouchID *devs = SDL_GetTouchDevices( &dev_count );

	for ( int i=0; devs && ( i < dev_count ) && !retval; i++ )
	{
		int finger_count=0;
		SDL_Finger **fingers = SDL_GetTouchFingers( devs[i], &finger_count );

		if ( fingers && ( finger_count > 0 ) )
			retval = true;

		SDL_free( fingers );
	}

	SDL_free( devs );
	return retval;
}

void FeJoystick::init()
{
	int count=0;
	SDL_JoystickID *ids = SDL_GetJoysticks( &count );

	for ( int i=0; ids && ( i < count ); i++ )
	{
		bool is_new;
		add_device( ids[i], &is_new );
	}

	SDL_free( ids );
}

void FeJoystick::shutdown()
{
	for ( unsigned int i=0; i < Count; i++ )
	{
		if ( g_slots[i].joy )
			SDL_CloseJoystick( g_slots[i].joy );

		g_slots[i] = JoySlot();
	}
}

void FeJoystick::update()
{
	SDL_UpdateJoysticks();
}

void FeJoystick::reset_axis_state()
{
	SDL_UpdateJoysticks();

	for ( unsigned int i=0; i < Count; i++ )
	{
		if ( g_slots[i].joy )
			sync_slot_state( g_slots[i], false );
	}
}

int FeJoystick::add_device( uint32_t instance_id, bool *is_new )
{
	int slot = find_slot( instance_id );
	if ( slot >= 0 )
	{
		*is_new = false;
		return slot;
	}

	*is_new = true;

	for ( unsigned int i=0; i < Count; i++ )
	{
		if ( g_slots[i].joy )
			continue;

		SDL_Joystick *joy = SDL_OpenJoystick( instance_id );
		if ( !joy )
		{
			FeLog() << "Error opening joystick: " << SDL_GetError() << std::endl;
			return -1;
		}

		// Ignore things that report no axes, buttons or hats (i.e. the
		// motion sensor "joysticks" exposed by some game pads)
		if (( SDL_GetNumJoystickAxes( joy ) <= 0 )
			&& ( SDL_GetNumJoystickButtons( joy ) <= 0 )
			&& ( SDL_GetNumJoystickHats( joy ) <= 0 ))
		{
			SDL_CloseJoystick( joy );
			*is_new = false;
			return -1;
		}

		g_slots[i] = JoySlot();
		g_slots[i].joy = joy;
		g_slots[i].id = instance_id;

		const char *name = SDL_GetJoystickName( joy );
		g_slots[i].name = name ? name : "";

		sync_slot_state( g_slots[i], true );

		FeDebug() << "Joystick " << i << " connected: " << g_slots[i].name << std::endl;
		return (int)i;
	}

	FeLog() << "Ignoring joystick, only " << Count << " joysticks are supported." << std::endl;
	return -1;
}

int FeJoystick::remove_device( uint32_t instance_id )
{
	int slot = find_slot( instance_id );
	if ( slot < 0 )
		return -1;

	FeDebug() << "Joystick " << slot << " disconnected: " << g_slots[slot].name << std::endl;

	SDL_CloseJoystick( g_slots[slot].joy );
	g_slots[slot] = JoySlot();
	return slot;
}

bool FeJoystick::isConnected( unsigned int joy )
{
	return (( joy < Count ) && ( g_slots[joy].joy != NULL ));
}

std::string FeJoystick::getName( unsigned int joy )
{
	if ( !isConnected( joy ) )
		return "";

	return g_slots[joy].name;
}

float FeJoystick::getAxisPosition( unsigned int joy, int axis )
{
	if ( !isConnected( joy ) )
		return 0.f;

	SDL_Joystick *j = g_slots[joy].joy;

	if (( axis == PovX ) || ( axis == PovY ))
	{
		if ( SDL_GetNumJoystickHats( j ) <= 0 )
			return 0.f;

		Uint8 hat = SDL_GetJoystickHat( j, 0 );

		if ( axis == PovX )
			return ( hat & SDL_HAT_RIGHT ) ? 100.f : (( hat & SDL_HAT_LEFT ) ? -100.f : 0.f );

		// As with the Linux joystick driver SFML used: Down is positive
		return ( hat & SDL_HAT_DOWN ) ? 100.f : (( hat & SDL_HAT_UP ) ? -100.f : 0.f );
	}

	for ( int i=0; i < g_sdl_axis_count; i++ )
	{
		if ( g_sdl_axis_to_fe[i] == axis )
		{
			if ( i >= SDL_GetNumJoystickAxes( j ) )
				return 0.f;

			return normalize_axis( SDL_GetJoystickAxis( j, i ) );
		}
	}

	return 0.f;
}

bool FeJoystick::isButtonPressed( unsigned int joy, unsigned int button )
{
	if ( !isConnected( joy ) || ( button >= ButtonCount ) )
		return false;

	SDL_Joystick *j = g_slots[joy].joy;
	if ( (int)button >= SDL_GetNumJoystickButtons( j ) )
		return false;

	return SDL_GetJoystickButton( j, (int)button );
}

void FeJoystick::translate_axis( uint32_t instance_id,
	uint8_t sdl_axis, int16_t value, std::vector<FeEvent> &out )
{
	int slot = find_slot( instance_id );
	if (( slot < 0 ) || ( sdl_axis >= g_sdl_axis_count ))
		return;

	int axis = g_sdl_axis_to_fe[ sdl_axis ];
	float pos = normalize_axis( value );
	float prev = g_slots[slot].last[axis];

	if ( pos == prev )
		return;

	float delta = pos - prev;
	int dir = ( delta > 0.f ) ? 1 : -1;
	bool endpoint = is_axis_endpoint( pos );

	if ( !endpoint )
	{
		int prev_dir = g_slots[slot].last_dir[axis];
		float thresh = ( ( prev_dir != 0 ) && ( dir != prev_dir ) )
			? JOY_AXIS_REVERSAL_HYSTERESIS
			: JOY_AXIS_REPORT_THRESHOLD;

		if ( std::fabs( delta ) < thresh )
			return;
	}

	g_slots[slot].last[axis] = pos;
	g_slots[slot].last_dir[axis] = endpoint ? 0 : dir;

	FeEvent ev;
	ev.type = FeEvent::JoystickMoved;
	ev.joystickMove.joystickId = slot;
	ev.joystickMove.axis = axis;
	ev.joystickMove.position = pos;
	out.push_back( ev );
}

void FeJoystick::translate_hat( uint32_t instance_id,
	uint8_t hat, uint8_t value, std::vector<FeEvent> &out )
{
	int slot = find_slot( instance_id );
	if (( slot < 0 ) || ( hat != 0 ))
		return;

	float x = ( value & SDL_HAT_RIGHT ) ? 100.f : (( value & SDL_HAT_LEFT ) ? -100.f : 0.f );
	float y = ( value & SDL_HAT_DOWN ) ? 100.f : (( value & SDL_HAT_UP ) ? -100.f : 0.f );

	struct { int axis; float pos; } changes[] = { { PovX, x }, { PovY, y } };

	for ( int i=0; i < 2; i++ )
	{
		if ( g_slots[slot].last[ changes[i].axis ] == changes[i].pos )
			continue;

		g_slots[slot].last[ changes[i].axis ] = changes[i].pos;

		FeEvent ev;
		ev.type = FeEvent::JoystickMoved;
		ev.joystickMove.joystickId = slot;
		ev.joystickMove.axis = changes[i].axis;
		ev.joystickMove.position = changes[i].pos;
		out.push_back( ev );
	}
}

void FeJoystick::translate_button( uint32_t instance_id,
	uint8_t button, bool down, std::vector<FeEvent> &out )
{
	int slot = find_slot( instance_id );
	if (( slot < 0 ) || ( button >= ButtonCount ))
		return;

	FeEvent ev;
	ev.type = down ? FeEvent::JoystickButtonPressed : FeEvent::JoystickButtonReleased;
	ev.joystickButton.joystickId = slot;
	ev.joystickButton.button = button;
	out.push_back( ev );
}
