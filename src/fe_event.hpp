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

#ifndef FE_EVENT_HPP
#define FE_EVENT_HPP

//
// Platform independent input event types and live input state queries.
//
// This header deliberately does not include any SDL headers.  The event
// layout mirrors the SFML 2 sf::Event layout that Attract-Mode's input
// handling was written against, so that the input mapping state machines
// (FeInputMap, key repeat, joystick guards, etc.) behave identically.
//

#include <cstdint>
#include <string>
#include <vector>
#include "fe_math.hpp"

//
// Key codes.  The numeric values are the indexes into
// FeInputSingle::keyStrings[] (and so are what is written to attract.cfg),
// they MUST NOT be reordered.
//
namespace FeKey
{
	enum Code
	{
		Unknown = -1,
		A = 0, B, C, D, E, F, G, H, I, J, K, L, M,
		N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
		Num0, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,
		Escape,
		LControl, LShift, LAlt, LSystem,
		RControl, RShift, RAlt, RSystem,
		Menu,
		LBracket, RBracket, SemiColon, Comma, Period, Quote, Slash,
		BackSlash, Tilde, Equal, Dash, Space, Return, BackSpace, Tab,
		PageUp, PageDown, End, Home, Insert, Delete,
		Add, Subtract, Multiply, Divide,
		Left, Right, Up, Down,
		Numpad0, Numpad1, Numpad2, Numpad3, Numpad4,
		Numpad5, Numpad6, Numpad7, Numpad8, Numpad9,
		F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12, F13, F14, F15,
		Pause,
		KeyCount
	};

	// Convert between our key codes and SDL key codes (SDL_Keycode).
	// Key codes are layout dependent (the key that produces 'A' on the
	// user's layout is FeKey::A), as they were with SFML on X11.
	//
	Code from_sdl_keycode( uint32_t sdl_keycode );
	uint32_t to_sdl_keycode( int code ); // returns 0 (SDLK_UNKNOWN) if unmapped
}

namespace FeKeyboard
{
	// live state, only valid for keys pressed while our window has focus
	bool isKeyPressed( int key_code );
}

namespace FeMouse
{
	enum Button { Left, Right, Middle, XButton1, XButton2, ButtonCount };

	bool isButtonPressed( int button );

	// position relative to our window (logical coordinates)
	FeVector2i getPosition();
}

namespace FeTouch
{
	// true if any finger is currently touching a touch device
	bool isDown();
}

namespace FeJoystick
{
	const unsigned int Count = 8;			// max joysticks tracked
	const unsigned int ButtonCount = 32;	// max buttons tracked per joystick

	// Axis ids.  Values are in the range [-100.0, 100.0]
	enum Axis { X, Y, Z, R, U, V, PovX, PovY, AxisCount };

	// Call once after the SDL joystick subsystem has been initialized.
	// Opens any joysticks that are already connected.
	void init();
	void shutdown();

	// refresh the state of all joysticks
	void update();

	// re-sync cached axis/hat tracking to live hardware positions and clear hysteresis
	void reset_axis_state();

	bool isConnected( unsigned int joy );
	std::string getName( unsigned int joy );
	float getAxisPosition( unsigned int joy, int axis );
	bool isButtonPressed( unsigned int joy, unsigned int button );
}

struct FeEvent
{
	struct SizeEvent
	{
		unsigned int width;
		unsigned int height;
	};

	struct KeyEvent
	{
		int code;			// FeKey::Code
		bool alt;
		bool control;
		bool shift;
		bool system;
	};

	struct TextEvent
	{
		uint32_t unicode;
	};

	struct MouseMoveEvent
	{
		int x;				// logical window coordinates
		int y;
		int xrel;
		int yrel;
	};

	struct MouseButtonEvent
	{
		int button;			// FeMouse::Button
		int x;
		int y;
	};

	struct MouseWheelEvent
	{
		int delta;
		int x;
		int y;
	};

	struct JoystickConnectEvent
	{
		unsigned int joystickId;
	};

	struct JoystickMoveEvent
	{
		unsigned int joystickId;
		int axis;			// FeJoystick::Axis
		float position;		// [-100.0, 100.0]
	};

	struct JoystickButtonEvent
	{
		unsigned int joystickId;
		unsigned int button;
	};

	struct TouchEvent
	{
		unsigned int finger;
		int x;
		int y;
	};

	enum EventType
	{
		Closed,
		Resized,
		LostFocus,
		GainedFocus,
		TextEntered,
		KeyPressed,
		KeyReleased,
		MouseWheelMoved,
		MouseButtonPressed,
		MouseButtonReleased,
		MouseMoved,
		JoystickButtonPressed,
		JoystickButtonReleased,
		JoystickMoved,
		JoystickConnected,
		JoystickDisconnected,
		TouchBegan,
		TouchMoved,
		TouchEnded,
		Count
	};

	FeEvent() noexcept
		: type( Count ),
		mouseMove()
	{
	}

	EventType type;

	// mouseMove is first as it is the largest member, so that the default
	// initialization above clears the whole union
	union
	{
		MouseMoveEvent mouseMove;
		SizeEvent size;
		KeyEvent key;
		TextEvent text;
		MouseButtonEvent mouseButton;
		MouseWheelEvent mouseWheel;
		JoystickMoveEvent joystickMove;
		JoystickButtonEvent joystickButton;
		JoystickConnectEvent joystickConnect;
		TouchEvent touch;
	};
};

//
// Joystick device management and translation of raw SDL joystick events.
// These are called by FeWindow, nothing else should need them.
//
namespace FeJoystick
{
	// Open the joystick with the given SDL instance id.  Returns the slot
	// (index) that it has been assigned, or -1 if it couldn't be added.
	// *is_new is set to false if we already had this joystick open.
	int add_device( uint32_t instance_id, bool *is_new );

	// Close the joystick with the given SDL instance id.  Returns the slot
	// that it was in or -1 if we weren't tracking it.
	int remove_device( uint32_t instance_id );

	// Translate SDL joystick events into FeEvents (appended to "out")
	void translate_axis( uint32_t instance_id, uint8_t sdl_axis, int16_t value,
		std::vector<FeEvent> &out );

	void translate_hat( uint32_t instance_id, uint8_t hat, uint8_t value,
		std::vector<FeEvent> &out );

	void translate_button( uint32_t instance_id, uint8_t button, bool down,
		std::vector<FeEvent> &out );
}

#endif
