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

#ifndef FE_WINDOW_HPP
#define FE_WINDOW_HPP

#include <memory>
#include <cstdint>
#include <chrono>
#include <vector>
#include "fe_event.hpp"
#include "fe_graphics.hpp"
#include "fe_math.hpp"

struct SDL_Window;
typedef struct SDL_GLContextState *SDL_GLContext;

class FeSettings;

class FeWindow
{
	friend void launch_callback( void *o );
	friend void wait_callback( void *o );

protected:
	SDL_Window *m_window;
	SDL_GLContext m_gl_ctx;
	FeSettings &m_fes;
	unsigned int m_running_pid;
	void *m_running_wnd;

private:
#ifdef _WIN32
	SDL_Window *m_blackout;
#endif
	int m_win_mode;
	bool m_is_open;
	bool m_key_repeat;
	bool m_sdl_initialized;
	bool m_hidden_for_launch;
	FeVector2i m_rel_mouse_pos;
	std::vector<FeEvent> m_pending_events;
	std::unique_ptr<FeRenderTarget> m_render_target;
	int64_t m_stats_game_id;
	std::chrono::steady_clock::time_point m_stats_segment_start;

	void pump_sdl_events();
	void flush_input_events();
	void mark_closed();
	bool is_wayland_disconnected() const;
	bool sync_window_and_gl( bool notify_resize );

public:
	FeWindow( FeSettings &fes );
	~FeWindow();

	void initial_create();		// first time window creation
	bool run();					// run the currently selected game (blocking). returns false if window closed in the interim
	void on_exit();				// called before exiting frontend

	// return true if there is another process (i.e. a paused emulator) that we are currently running
	bool has_running_process();

	void display();
	void close();
	bool hasFocus();
	bool isOpen();

	void clear();
	void draw( const FeDrawable &drawable, const FeRenderStates &states = FeRenderStates::Default );
	bool pollEvent( FeEvent &e );

	FeVector2u getSize() const;
	FeVector2u getPixelSize() const;
	FeVector2i getPosition() const;
	void setMousePosition( const FeVector2i &pos );
	void setKeyRepeatEnabled( bool enabled );
	void startTextInput();
	void stopTextInput();

	void hide_for_launch();
	void restore_after_launch();
	void show_after_launch();

	bool check_quit_requested();
	void draw_fade_overlay( float alpha );
	bool run_fade_transition( float start_alpha, float end_alpha, int duration_ms, bool tick_layout );

	SDL_Window *get_sdl_window() const { return m_window; }
};

#endif
