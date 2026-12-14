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

#include "fe_util.hpp"
#include "fe_settings.hpp"
#include "fe_window.hpp"
#include "fe_gl.hpp"
#include "fe_present.hpp"
#include "fe_time.hpp"
#include "fe_utf.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <chrono>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#ifndef WINDOWS_XP
#include <dwmapi.h>
#endif
#endif

#ifdef __APPLE__
#include "fe_util_osx.hpp"
#endif

#if defined(__linux__) && defined(USE_WAYLAND_CLIENT)
#include <cerrno>
#include <poll.h>
#include <wayland-client-core.h>
#endif

#include <algorithm>
#include <cstring>
#include <iostream>
#include "nowide/fstream.hpp"

#ifdef _WIN32
void set_win32_foreground_window( HWND hwnd, HWND order )
{
	HWND hCurWnd = GetForegroundWindow();
	DWORD dwMyID = GetCurrentThreadId();
	DWORD dwCurID = GetWindowThreadProcessId( hCurWnd, NULL );
	AttachThreadInput( dwCurID, dwMyID, true );
	SetWindowPos( hwnd, order, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE );
	SetForegroundWindow( hwnd );
	SetFocus( hwnd );
	SetActiveWindow( hwnd );
	AttachThreadInput( dwCurID, dwMyID, false );
}

static HWND get_sdl_hwnd( SDL_Window *w )
{
	if ( !w )
		return NULL;

	return (HWND)SDL_GetPointerProperty(
		SDL_GetWindowProperties( w ),
		SDL_PROP_WINDOW_WIN32_HWND_POINTER,
		NULL );
}
#endif

class FeWindowPosition : public FeBaseConfigurable
{
public:
	FeVector2i m_pos;
	FeVector2u m_size;

	static const char *FILENAME;

	FeWindowPosition( const FeVector2i &pos, const FeVector2u &size )
		: m_pos( pos ),
		m_size( size )
	{
	}

	int process_setting( const std::string &setting,
		const std::string &value,
		const std::string &filename )
	{
		size_t pos=0;
		std::string token;
		if ( setting.compare( "position" ) == 0 )
		{
			token_helper( value, pos, token, "," );
			m_pos.x = as_int( token );

			token_helper( value, pos, token );
			m_pos.y = as_int( token );
		}
		else if ( setting.compare( "size" ) == 0 )
		{
			token_helper( value, pos, token, "," );
			m_size.x = as_int( token );

			token_helper( value, pos, token );
			m_size.y = as_int( token );
		}
		return 1;
	}

	void save( const std::string &filename )
	{
		nowide::ofstream outfile( filename.c_str() );
		if ( outfile.is_open() )
		{
			outfile << "position " << m_pos.x << "," << m_pos.y << std::endl;
			outfile << "size " << m_size.x << "," << m_size.y << std::endl;
		}
		outfile.close();
	}
};

bool is_multimon_config( FeSettings &fes )
{
	return (( fes.get_info_bool( FeSettings::MultiMon ) )
		&& ( !is_windowed_mode( fes.get_window_mode() ) ));
}

const char *FeWindowPosition::FILENAME = "window.am";

FeWindow::FeWindow( FeSettings &fes )
	: m_window( NULL ),
	m_gl_ctx( NULL ),
	m_fes( fes ),
	m_running_pid( 0 ),
	m_running_wnd( NULL ),
#ifdef _WIN32
	m_blackout( NULL ),
#endif
	m_win_mode( 0 ),
	m_is_open( false ),
	m_key_repeat( false ),
	m_sdl_initialized( false ),
	m_hidden_for_launch( false ),
	m_rel_mouse_pos( 0, 0 ),
	m_stats_game_id( -1 )
{
	init_pause_trigger();
}

FeWindow::~FeWindow()
{
	if ( m_running_pid && process_exists( m_running_pid ) )
		kill_program( m_running_pid );

	if ( m_stats_game_id > 0 )
	{
		m_fes.log_stats_event( m_stats_game_id, "exit", 0, 0 );
		m_stats_game_id = -1;
	}

	close();

	if ( m_sdl_initialized )
	{
		FeJoystick::shutdown();
		SDL_QuitSubSystem( SDL_INIT_VIDEO | SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD );
		m_sdl_initialized = false;
	}
}

void FeWindow::display()
{
	if ( m_window && m_is_open )
	{
		if ( is_wayland_disconnected() )
		{
			FeDebug() << "Wayland display disconnected; closing window" << std::endl;
			mark_closed();
			return;
		}
		SDL_GL_SwapWindow( m_window );
	}

#if defined(_WIN32) && !defined(WINDOWS_XP)
	if ( m_win_mode != FeSettings::Fullscreen )
		DwmFlush();
#endif
}

void FeWindow::initial_create()
{
	if ( !m_sdl_initialized )
	{
		SDL_SetHintWithPriority( SDL_HINT_VIDEO_DRIVER, "wayland", SDL_HINT_DEFAULT );
		SDL_SetHint( SDL_HINT_APP_NAME, "Attract-Mode" );
		SDL_SetHint( SDL_HINT_TOUCH_MOUSE_EVENTS, "0" );
		SDL_SetHint( SDL_HINT_MOUSE_TOUCH_EVENTS, "0" );
		SDL_SetHint( SDL_HINT_NO_SIGNAL_HANDLERS, "1" );

		if ( !SDL_Init( SDL_INIT_VIDEO | SDL_INIT_JOYSTICK | SDL_INIT_GAMEPAD ) )
		{
			FeLog() << "Error initializing SDL3: " << SDL_GetError() << std::endl;
			return;
		}
		m_sdl_initialized = true;
		FeJoystick::init();
		m_fes.on_joystick_connect();
	}

	m_pending_events.clear();
	m_fes.reset_input_state();
	FeJoystick::reset_axis_state();
	m_hidden_for_launch = false;

	// Tear down any existing window/context if recreating after mode change
	if ( m_gl_ctx )
	{
		if ( m_window )
			SDL_GL_MakeCurrent( m_window, m_gl_ctx );
		m_render_target.reset();
		FeRenderTarget::resetGLState( 0, 0 );
		if ( m_window )
			SDL_GL_MakeCurrent( m_window, NULL );
		SDL_GL_DestroyContext( m_gl_ctx );
		m_gl_ctx = NULL;
	}
	else
	{
		m_render_target.reset();
	}
	fe_gl::reset();
	if ( m_window )
	{
		SDL_DestroyWindow( m_window );
		m_window = NULL;

		SDL_PumpEvents();
		SDL_Event stale_ev;
		while ( SDL_PeepEvents( &stale_ev, 1, SDL_GETEVENT, SDL_EVENT_WINDOW_FIRST, SDL_EVENT_WINDOW_LAST ) > 0 ) {}
	}
#ifdef _WIN32
	if ( m_blackout )
	{
		SDL_DestroyWindow( m_blackout );
		m_blackout = NULL;
	}
#endif

	bool do_multimon = is_multimon_config( m_fes );
	m_win_mode = m_fes.get_window_mode();

	FeVector2i wpos( 0, 0 );
	FeVector2u wsize( 1920, 1080 );

	SDL_DisplayID primary = SDL_GetPrimaryDisplay();
	SDL_Rect primary_bounds{ 0, 0, 1920, 1080 };
	if ( primary != 0 && SDL_GetDisplayBounds( primary, &primary_bounds ) )
	{
		wpos.x = primary_bounds.x;
		wpos.y = primary_bounds.y;
		wsize.x = static_cast<unsigned int>( primary_bounds.w );
		wsize.y = static_cast<unsigned int>( primary_bounds.h );
	}

	if ( do_multimon )
	{
		int count = 0;
		SDL_DisplayID *displays = SDL_GetDisplays( &count );
		if ( displays && count > 0 )
		{
			int min_x = 0, min_y = 0, max_x = 0, max_y = 0;
			bool first = true;
			for ( int i = 0; i < count; ++i )
			{
				SDL_Rect b;
				if ( SDL_GetDisplayBounds( displays[i], &b ) )
				{
					if ( first )
					{
						min_x = b.x;
						min_y = b.y;
						max_x = b.x + b.w;
						max_y = b.y + b.h;
						first = false;
					}
					else
					{
						min_x = std::min( min_x, b.x );
						min_y = std::min( min_y, b.y );
						max_x = std::max( max_x, b.x + b.w );
						max_y = std::max( max_y, b.y + b.h );
					}
				}
			}
			if ( !first )
			{
				wpos.x = min_x;
				wpos.y = min_y;
				wsize.x = static_cast<unsigned int>( max_x - min_x );
				wsize.y = static_cast<unsigned int>( max_y - min_y );
			}
		}
		SDL_free( displays );
	}

#ifdef _WIN32
	if ( m_win_mode == FeSettings::Default )
	{
		wpos.x -= 1;
		wpos.y -= 1;
		wsize.x += 2;
		wsize.y += 2;
	}
#endif

	if ( is_windowed_mode( m_win_mode ) )
	{
		FeWindowPosition win_pos(
			FeVector2i( 0, 0 ),
			FeVector2u( 480, 320 ) );

		win_pos.load_from_file( m_fes.get_config_dir() + FeWindowPosition::FILENAME );

		wpos = win_pos.m_pos;
		wsize = win_pos.m_size;
	}

	SDL_GL_SetAttribute( SDL_GL_DOUBLEBUFFER, 1 );
	SDL_GL_SetAttribute( SDL_GL_RED_SIZE, 8 );
	SDL_GL_SetAttribute( SDL_GL_GREEN_SIZE, 8 );
	SDL_GL_SetAttribute( SDL_GL_BLUE_SIZE, 8 );
	SDL_GL_SetAttribute( SDL_GL_ALPHA_SIZE, 8 );
	SDL_GL_SetAttribute( SDL_GL_DEPTH_SIZE, 0 );
	SDL_GL_SetAttribute( SDL_GL_STENCIL_SIZE, 0 );
	SDL_GL_SetAttribute( SDL_GL_CONTEXT_MAJOR_VERSION, 3 );
	SDL_GL_SetAttribute( SDL_GL_CONTEXT_MINOR_VERSION, 3 );
	SDL_GL_SetAttribute( SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY );

	SDL_WindowFlags win_flags = SDL_WINDOW_OPENGL | SDL_WINDOW_HIGH_PIXEL_DENSITY;
	switch ( m_win_mode )
	{
	case FeSettings::Fullscreen:
		win_flags |= SDL_WINDOW_FULLSCREEN;
		break;

	case FeSettings::Window:
		win_flags |= SDL_WINDOW_RESIZABLE;
		break;

	case FeSettings::WindowNoBorder:
		win_flags |= SDL_WINDOW_BORDERLESS;
		break;

	case FeSettings::Default:
	default:
		win_flags |= SDL_WINDOW_BORDERLESS;
		if ( !do_multimon )
			win_flags |= SDL_WINDOW_FULLSCREEN;
		break;
	}

#ifdef _WIN32
	if ( m_win_mode == FeSettings::Fullscreen )
	{
		m_blackout = SDL_CreateWindow( "", static_cast<int>( wsize.x ) + 2, static_cast<int>( wsize.y ) + 2,
			SDL_WINDOW_BORDERLESS );
		if ( m_blackout )
		{
			SDL_SetWindowPosition( m_blackout, -1, -1 );
			HWND bhwnd = get_sdl_hwnd( m_blackout );
			if ( bhwnd )
			{
				LONG_PTR style = GetWindowLongPtr( bhwnd, GWL_EXSTYLE );
				SetWindowLongPtr( bhwnd, GWL_EXSTYLE, style | WS_EX_TOOLWINDOW );
			}
		}
	}
#endif

	SDL_PropertiesID props = SDL_CreateProperties();
	SDL_SetStringProperty( props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, "Attract-Mode" );
	SDL_SetNumberProperty( props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, static_cast<Sint64>( wsize.x ) );
	SDL_SetNumberProperty( props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, static_cast<Sint64>( wsize.y ) );
	if ( is_windowed_mode( m_win_mode ) || do_multimon )
	{
		SDL_SetNumberProperty( props, SDL_PROP_WINDOW_CREATE_X_NUMBER, wpos.x );
		SDL_SetNumberProperty( props, SDL_PROP_WINDOW_CREATE_Y_NUMBER, wpos.y );
	}
	SDL_SetBooleanProperty( props, SDL_PROP_WINDOW_CREATE_OPENGL_BOOLEAN, true );
	SDL_SetBooleanProperty( props, SDL_PROP_WINDOW_CREATE_HIGH_PIXEL_DENSITY_BOOLEAN, true );
	SDL_SetBooleanProperty( props, SDL_PROP_WINDOW_CREATE_FULLSCREEN_BOOLEAN, ( win_flags & SDL_WINDOW_FULLSCREEN ) != 0 );
	SDL_SetBooleanProperty( props, SDL_PROP_WINDOW_CREATE_BORDERLESS_BOOLEAN, ( win_flags & SDL_WINDOW_BORDERLESS ) != 0 );
	SDL_SetBooleanProperty( props, SDL_PROP_WINDOW_CREATE_RESIZABLE_BOOLEAN, ( win_flags & SDL_WINDOW_RESIZABLE ) != 0 );

	m_window = SDL_CreateWindowWithProperties( props );
	SDL_DestroyProperties( props );

	if ( !m_window )
	{
		FeLog() << "Error creating SDL3 window: " << SDL_GetError() << std::endl;
		return;
	}

	m_gl_ctx = SDL_GL_CreateContext( m_window );
	if ( !m_gl_ctx )
	{
		FeDebug() << "OpenGL 3.3 Compatibility Profile unavailable (" << SDL_GetError()
			<< "), falling back to Core Profile." << std::endl;

		SDL_GL_SetAttribute( SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE );
		m_gl_ctx = SDL_GL_CreateContext( m_window );
	}

	if ( !m_gl_ctx )
	{
		FeLog() << "Error creating OpenGL context: " << SDL_GetError() << std::endl;
		SDL_DestroyWindow( m_window );
		m_window = NULL;
		return;
	}

	SDL_GL_MakeCurrent( m_window, m_gl_ctx );
	fe_gl::init();

#if defined(_WIN32) && !defined(WINDOWS_XP)
	SDL_GL_SetSwapInterval( m_win_mode == FeSettings::Fullscreen ? 1 : 0 );
#else
	if ( !SDL_GL_SetSwapInterval( 1 ) )
		SDL_GL_SetSwapInterval( 0 );
#endif

	SDL_HideCursor();
	m_is_open = true;

	FeRenderTarget::resetGLState( static_cast<int>( wsize.x ), static_cast<int>( wsize.y ) );

	// Clear and swap once immediately to avoid a white flash on startup
	// and commit the initial Wayland surface so the compositor sends configure events.
	clear();
	display();

	sync_window_and_gl( false );

#ifdef __APPLE__
	if ( m_win_mode == FeSettings::Default )
		osx_hide_menu_bar();
#endif

	FeVector2u log_size = getSize();
	FeVector2u actual = getPixelSize();
	FeDebug() << "Created Attract-Mode Window (" << ( SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "unknown" )
		<< "): " << wsize.x << "x" << wsize.y << " @ "
		<< wpos.x << "," << wpos.y << " [OpenGL surface: "
		<< actual.x << "x" << actual.y << "]" << std::endl;

#ifdef _WIN32
	set_win32_foreground_window( get_sdl_hwnd( m_window ), HWND_TOP );
#endif

	const int cap_w = ( log_size.x > 0 ) ? static_cast<int>( log_size.x ) : static_cast<int>( wsize.x );
	const int cap_h = ( log_size.y > 0 ) ? static_cast<int>( log_size.y ) : static_cast<int>( wsize.y );
	m_fes.init_mouse_capture( cap_w, cap_h );
	m_rel_mouse_pos = FeVector2i( cap_w / 2, cap_h / 2 );

	if ( m_fes.test_mouse_reset( 0, 0 ) )
	{
		SDL_SetWindowRelativeMouseMode( m_window, true );
		setMousePosition( m_rel_mouse_pos );
	}
	else
	{
		SDL_SetWindowRelativeMouseMode( m_window, false );
	}
}

static bool is_wayland_video_driver()
{
	const char *driver = SDL_GetCurrentVideoDriver();
	return ( driver && ( std::strcmp( driver, "wayland" ) == 0 ) );
}

void FeWindow::hide_for_launch()
{
	if ( !m_window || m_hidden_for_launch )
		return;

	// On Wayland, hiding/minimizing a fullscreen window destroys its wl_surface /
	// EGLSurface and causes NVIDIA EGL to fail on return. The compositor
	// suspends background frame callbacks automatically when the game takes focus.
	if ( is_wayland_video_driver() )
	{
		FeDebug() << "Wayland video driver active; keeping window surface alive for emulator launch" << std::endl;
		return;
	}

	FeDebug() << "Hiding Attract-Mode window for emulator launch" << std::endl;
	SDL_MinimizeWindow( m_window );
	SDL_HideWindow( m_window );
	m_hidden_for_launch = true;
}

class FeWindowRenderTarget : public FeRenderTarget
{
public:
	FeVector2u getSize() const override { return m_size; }
	bool setActive( bool active = true ) override
	{
		if ( active && m_size.x > 0 && m_size.y > 0 )
		{
			if ( fe_gl::BindFramebuffer )
				fe_gl::BindFramebuffer( GL_FRAMEBUFFER, 0 );
			glViewport( 0, 0, static_cast<GLsizei>( m_size.x ), static_cast<GLsizei>( m_size.y ) );
		}
		return true;
	}
};

bool FeWindow::sync_window_and_gl( bool notify_resize )
{
	if ( !m_window )
		return false;

	if ( m_gl_ctx )
	{
		SDL_GL_MakeCurrent( m_window, m_gl_ctx );
#if defined(_WIN32) && !defined(WINDOWS_XP)
		SDL_GL_SetSwapInterval( m_win_mode == FeSettings::Fullscreen ? 1 : 0 );
#else
		if ( !SDL_GL_SetSwapInterval( 1 ) )
			SDL_GL_SetSwapInterval( 0 );
#endif
	}

	// Sync with the windowing system (especially Wayland) and drain transient
	// configure/resize events so getSize()/getPixelSize() and GL viewport
	// reflect the actual compositor-assigned dimensions before rendering.
	SDL_SyncWindow( m_window );
	SDL_PumpEvents();

	const SDL_WindowID cur_wid = SDL_GetWindowID( m_window );
	SDL_Event sdl_ev;
	while ( SDL_PeepEvents( &sdl_ev, 1, SDL_GETEVENT, SDL_EVENT_WINDOW_FIRST, SDL_EVENT_WINDOW_LAST ) > 0 )
	{
		if ( sdl_ev.window.windowID != cur_wid )
			continue;

		if ( sdl_ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED || sdl_ev.type == SDL_EVENT_WINDOW_DESTROYED )
		{
			mark_closed();
		}
		else if ( sdl_ev.type == SDL_EVENT_WINDOW_FOCUS_GAINED )
		{
			FeEvent ev;
			ev.type = FeEvent::GainedFocus;
			m_pending_events.push_back( ev );
		}
		else if ( sdl_ev.type == SDL_EVENT_WINDOW_FOCUS_LOST )
		{
			m_fes.reset_input_state();
			FeJoystick::reset_axis_state();
			FeEvent ev;
			ev.type = FeEvent::LostFocus;
			m_pending_events.push_back( ev );
		}
	}

	if ( m_is_open && is_wayland_disconnected() )
	{
		FeDebug() << "Wayland display disconnected; closing window" << std::endl;
		mark_closed();
	}

	int w = 0, h = 0;
	SDL_GetWindowSizeInPixels( m_window, &w, &h );

	int lw = 0, lh = 0;
	SDL_GetWindowSize( m_window, &lw, &lh );

	if ( m_gl_ctx )
		FeRenderTarget::resetGLState( w, h );

	if ( ( w > 0 ) && ( h > 0 ) )
	{
		if ( !m_render_target )
			m_render_target = std::make_unique<FeWindowRenderTarget>();

		m_render_target->setSize( FeVector2u( static_cast<unsigned int>( w ), static_cast<unsigned int>( h ) ) );
		const float ortho_w = static_cast<float>( ( lw > 0 ) ? lw : w );
		const float ortho_h = static_cast<float>( ( lh > 0 ) ? lh : h );
		m_render_target->setOrtho( 0.f, ortho_w, ortho_h, 0.f );
	}

	if ( notify_resize && ( w > 0 ) && ( h > 0 ) )
	{
		if ( FePresent *fep = FePresent::script_get_fep() )
			fep->on_window_resized( ( lw > 0 ) ? lw : w, ( lh > 0 ) ? lh : h );
	}

	return isOpen();
}

void FeWindow::flush_input_events()
{
	SDL_ResetKeyboard();

	std::vector<FeEvent> kept;
	FeEvent ev;
	while ( pollEvent( ev ) )
	{
		if ( ev.type == FeEvent::Closed )
		{
			kept.push_back( ev );
			break;
		}
		else if ( ev.type == FeEvent::Resized
			|| ev.type == FeEvent::GainedFocus
			|| ev.type == FeEvent::LostFocus )
		{
			kept.push_back( ev );
		}
		else if ( ev.type == FeEvent::JoystickConnected
			|| ev.type == FeEvent::JoystickDisconnected )
		{
			m_fes.on_joystick_connect();
		}
	}

	if ( !kept.empty() )
		m_pending_events.insert( m_pending_events.begin(), kept.begin(), kept.end() );

	m_fes.reset_input_state();
	FeJoystick::reset_axis_state();
}

void FeWindow::restore_after_launch()
{
	if ( m_window )
	{
		SDL_ShowWindow( m_window );
		SDL_RaiseWindow( m_window );
		SDL_PumpEvents();
	}
	sync_window_and_gl( true );
	flush_input_events();
}

void FeWindow::show_after_launch()
{
	if ( !m_window )
		return;

#if defined(__linux__)
	if ( m_hidden_for_launch || ( !is_wayland_video_driver() && ( m_fes.get_window_mode() == FeSettings::Fullscreen ) ) )
	{
		SDL_ShowWindow( m_window );
		SDL_RestoreWindow( m_window );
	}
	SDL_ShowWindow( m_window );
	SDL_RaiseWindow( m_window );
	SDL_PumpEvents();
	sync_window_and_gl( true );
#elif defined(_WIN32)
	if ( m_win_mode == FeSettings::Fullscreen )
	{
		SDL_ShowWindow( m_window );
		set_win32_foreground_window( get_sdl_hwnd( m_window ), HWND_TOP );
	}
	else
	{
		set_win32_foreground_window( get_sdl_hwnd( m_window ), HWND_TOP );
	}
	sync_window_and_gl( true );
#else
	sync_window_and_gl( true );
#endif
	flush_input_events();
	m_hidden_for_launch = false;
}

bool FeWindow::check_quit_requested()
{
	if ( !isOpen() )
		return true;

	SDL_PumpEvents();
	if ( is_wayland_disconnected() )
	{
		FeDebug() << "Wayland display disconnected; closing window" << std::endl;
		mark_closed();
		return true;
	}

	SDL_Event sdl_ev;
	if ( SDL_PeepEvents( &sdl_ev, 1, SDL_GETEVENT, SDL_EVENT_QUIT, SDL_EVENT_QUIT ) > 0 )
	{
		mark_closed();
		return true;
	}

	const SDL_WindowID cur_wid = SDL_GetWindowID( m_window );
	if ( SDL_PeepEvents( &sdl_ev, 1, SDL_GETEVENT, SDL_EVENT_WINDOW_CLOSE_REQUESTED, SDL_EVENT_WINDOW_CLOSE_REQUESTED ) > 0
		&& sdl_ev.window.windowID == cur_wid )
	{
		mark_closed();
		return true;
	}

	if ( SDL_PeepEvents( &sdl_ev, 1, SDL_GETEVENT, SDL_EVENT_WINDOW_DESTROYED, SDL_EVENT_WINDOW_DESTROYED ) > 0
		&& sdl_ev.window.windowID == cur_wid )
	{
		mark_closed();
		return true;
	}

	return false;
}

void FeWindow::draw_fade_overlay( float alpha )
{
	if ( !m_window || !m_gl_ctx || alpha <= 0.0f )
		return;

	if ( alpha > 1.0f )
		alpha = 1.0f;

	FeVector2u log = getSize();
	if ( log.x == 0 || log.y == 0 )
		return;

	FeRectangleShape fade_rect( FeVector2f( static_cast<float>( log.x ), static_cast<float>( log.y ) ) );
	fade_rect.setFillColor( FeColor( 0, 0, 0, static_cast<uint8_t>( alpha * 255.0f + 0.5f ) ) );
	draw( fade_rect );
}

bool FeWindow::run_fade_transition( float start_alpha, float end_alpha, int duration_ms, bool tick_layout )
{
	if ( !m_window || !m_gl_ctx )
		return isOpen();

	FePresent *fep = FePresent::script_get_fep();
	FeClock fade_clock;

	while ( true )
	{
		if ( check_quit_requested() )
			return false;

		const float elapsed_ms = static_cast<float>( fade_clock.getElapsedTime().asMilliseconds() );
		const float t = ( duration_ms > 0 )
			? std::min( 1.0f, std::max( 0.0f, elapsed_ms / static_cast<float>( duration_ms ) ) )
			: 1.0f;
		const float alpha = start_alpha + ( end_alpha - start_alpha ) * t;

		if ( tick_layout && fep )
			fep->tick();

		if ( fep )
			fep->redraw_surfaces();

		clear();
		if ( fep )
			draw( *fep );
		draw_fade_overlay( alpha );
		display();

		if ( t >= 1.0f )
			break;

		const float frame_ms = static_cast<float>( fade_clock.getElapsedTime().asMilliseconds() ) - elapsed_ms;
		if ( frame_ms < 4.0f )
			fe_sleep( fe_milliseconds( 4 ) );
	}

	return !check_quit_requested();
}

void launch_callback( void *o )
{
#if defined(__linux__)
	FeWindow *win = (FeWindow *)o;
	if ( win->m_fes.get_window_mode() == FeSettings::Fullscreen )
	{
		// Keep the SDL_Window and OpenGL context alive so textures/FBOs/shaders
		// do not need to be destroyed and reloaded on emulator exit.
		win->hide_for_launch();
	}
#else
	(void)o;
#endif
}

void wait_callback( void *o )
{
	FeWindow *win = (FeWindow *)o;

	if ( win->isOpen() )
	{
		FeEvent ev;
		while ( win->pollEvent( ev ) )
		{
			if ( ev.type == FeEvent::Closed )
				return;
		}
	}
}

bool FeWindow::run()
{
	FeVector2i reset_pos = FeMouse::getPosition();

	if ( m_fes.get_info_bool( FeSettings::MoveMouseOnLaunch ) )
	{
		FeVector2u ws = getSize();
		setMousePosition( FeVector2i( static_cast<int>( ws.x ) - 1, static_cast<int>( ws.y ) - 1 ) );
	}

	FeClock timer;

	bool is_relaunch = m_fes.is_last_launch( 0, 0 );

	std::string command, args, work_dir;
	FeEmulatorInfo *emu = NULL;
	m_fes.prep_for_launch( command, args, work_dir, emu );
	FePresent::script_process_magic_strings( args, 0, 0 );

	if ( !emu )
	{
		FeLog() << "Error getting emulator info for launch" << std::endl;
		return true;
	}

	int nbm_wait = as_int( emu->get_info( FeEmulatorInfo::NBM_wait ) );

	run_program_options_class opt;
	opt.exit_hotkey = emu->get_info( FeEmulatorInfo::Exit_hotkey );
	opt.pause_hotkey = emu->get_info( FeEmulatorInfo::Pause_hotkey );
	opt.joy_thresh = m_fes.get_joy_thresh();
	opt.launch_cb = (( nbm_wait <= 0 ) ? launch_callback : NULL );
	opt.wait_cb = wait_callback;
	opt.launch_opaque = this;

	bool have_paused_prog = m_running_pid && process_exists( m_running_pid );

	// Smoothly fade the active layout frame to black before hiding and spawning the game
	if ( !run_fade_transition( 0.0f, 1.0f, 250, false ) )
		return false;

#if defined(__linux__)
	if ( m_fes.get_window_mode() == FeSettings::Fullscreen )
		hide_for_launch();
#elif defined(_WIN32)
	if ( m_win_mode == FeSettings::Fullscreen )
	{
		set_win32_foreground_window( get_sdl_hwnd( m_window ), HWND_BOTTOM );
		SDL_HideWindow( m_window );
		if ( m_blackout )
			set_win32_foreground_window( get_sdl_hwnd( m_blackout ), HWND_TOP );
	}
	else
	{
		set_win32_foreground_window( get_sdl_hwnd( m_window ), HWND_TOP );
		if ( !is_multimon_config( m_fes ))
			clear();
		display();
	}
#endif

	if ( have_paused_prog && is_relaunch )
	{
		if ( m_stats_game_id > 0 )
		{
			int paused_sec = static_cast<int>(
				std::chrono::duration_cast<std::chrono::seconds>(
					std::chrono::steady_clock::now() - m_stats_segment_start ).count() );
			m_fes.log_stats_event( m_stats_game_id, "resume", paused_sec, 0 );
		}
		m_stats_segment_start = std::chrono::steady_clock::now();

		FeLog() << "*** Resuming previously paused program, pid: " << m_running_pid << std::endl;
		resume_program( m_running_pid, m_running_wnd, &opt );
	}
	else
	{
		if ( have_paused_prog )
		{
			FeLog() << "*** Killing previously paused program, pid: " << m_running_pid << std::endl;
			kill_program( m_running_pid );

			m_running_pid = 0;
			m_running_wnd = NULL;
		}

		if ( m_stats_game_id > 0 )
		{
			m_fes.log_stats_event( m_stats_game_id, "exit", 0, 0 );
			m_stats_game_id = -1;
		}

		m_stats_game_id = m_fes.resolve_current_game_id();
		m_fes.log_stats_event( m_stats_game_id, "launch", 0, 0 );
		m_stats_segment_start = std::chrono::steady_clock::now();

		if ( !work_dir.empty() )
			FeLog() << " - Working directory: " << work_dir << std::endl;

		FeLog() << "*** Running: " << command << " " << args << std::endl;

		run_program(
			command,
			args,
			work_dir,
			NULL,
			NULL,
			( nbm_wait <= 0 ),
			&opt );
	}

	if ( opt.running_pid != 0 )
	{
		m_running_pid = opt.running_pid;
		m_running_wnd = opt.running_wnd;
	}
	else
	{
		m_running_pid = 0;
		m_running_wnd = NULL;
	}

	if ( nbm_wait > 0 )
	{
		FeDebug() << "Non-Blocking Wait Mode: nb_mode_wait=" << nbm_wait << " seconds, waiting..." << std::endl;
		bool done_wait = false;

		while ( !done_wait && isOpen() )
		{
			FeEvent ev;
			while ( pollEvent( ev ) )
			{
				if ( ev.type == FeEvent::Closed )
					return false;
			}

			if (( timer.getElapsedTime() >= fe_seconds( static_cast<float>( nbm_wait ) ) )
				&& hasFocus() )
			{
				FeDebug() << "Attract-Mode has focus, stopped non-blocking wait after "
					<< timer.getElapsedTime().asSeconds() << "s" << std::endl;

				done_wait = true;
			}
			else
				fe_sleep( fe_milliseconds( 25 ) );
		}

		if ( !isOpen() )
			return false;
	}

	int seg_sec = static_cast<int>(
		std::chrono::duration_cast<std::chrono::seconds>(
			std::chrono::steady_clock::now() - m_stats_segment_start ).count() );

	if ( opt.running_pid != 0 )
	{
		m_fes.log_stats_event( m_stats_game_id, "pause", seg_sec, 0 );
		m_stats_segment_start = std::chrono::steady_clock::now();
	}
	else
	{
		m_fes.log_stats_event( m_stats_game_id, "exit", seg_sec, opt.exit_code );
		m_stats_game_id = -1;
	}

#if defined(__linux__)
	restore_after_launch();
#elif defined(__APPLE__)
	osx_take_focus();
#elif defined(_WIN32)
	if ( m_win_mode == FeSettings::Fullscreen )
	{
		for ( int i = 0; i < 3; i++ )
		{
			clear();
			display();
		}
	}
#endif

	if ( m_fes.update_stats( 1, timer.getElapsedTime().asSeconds() ) )
	{
		FePresent *fep = FePresent::script_get_fep();
		if ( fep )
			fep->update_to_new_list();
	}

	if ( m_fes.get_info_bool( FeSettings::MoveMouseOnLaunch ) )
		setMousePosition( reset_pos );

	// Empty the window event queue and reset tracked input/axis state so we don't
	// trigger stale inputs queued during emulation
	flush_input_events();

	if ( !isOpen() )
		return false;

	FeDebug() << "Resuming frontend after game launch" << std::endl;

	return true;
}

void FeWindow::on_exit()
{
#ifdef _WIN32
	if ( m_blackout )
	{
		SDL_DestroyWindow( m_blackout );
		m_blackout = NULL;
	}
#endif

	if ( is_windowed_mode( m_win_mode ) && m_window )
	{
		FeWindowPosition win_pos( getPosition(), getSize() );
		win_pos.save( m_fes.get_config_dir() + FeWindowPosition::FILENAME );
	}
}

bool FeWindow::has_running_process()
{
	return ( m_running_pid != 0 );
}

void FeWindow::close()
{
	m_is_open = false;
	m_pending_events.clear();

	if ( m_gl_ctx )
	{
		if ( m_window )
			SDL_GL_MakeCurrent( m_window, m_gl_ctx );
		m_render_target.reset();
		FeRenderTarget::resetGLState( 0, 0 );
		if ( m_window )
			SDL_GL_MakeCurrent( m_window, NULL );
		SDL_GL_DestroyContext( m_gl_ctx );
		m_gl_ctx = NULL;
	}
	else
	{
		m_render_target.reset();
	}
	fe_gl::reset();

	if ( m_window )
	{
		SDL_DestroyWindow( m_window );
		m_window = NULL;
	}
}

bool FeWindow::hasFocus()
{
	if ( !m_window )
		return false;

	return ( SDL_GetWindowFlags( m_window ) & SDL_WINDOW_INPUT_FOCUS ) != 0;
}

bool FeWindow::isOpen()
{
	return ( m_window != NULL ) && m_is_open;
}

void FeWindow::clear()
{
	if ( m_window && m_gl_ctx )
	{
		if ( !m_render_target )
			m_render_target = std::make_unique<FeWindowRenderTarget>();

		FeVector2u px = getPixelSize();
		FeVector2u log = getSize();
		if ( px.x > 0 && px.y > 0 )
		{
			m_render_target->setSize( px );
			m_render_target->setOrtho( 0.f,
				static_cast<float>( ( log.x > 0 ) ? log.x : px.x ),
				static_cast<float>( ( log.y > 0 ) ? log.y : px.y ), 0.f );
		}

		m_render_target->setActive( true );
		glClearColor( 0.f, 0.f, 0.f, 1.f );
		glClear( GL_COLOR_BUFFER_BIT );
	}
}

void FeWindow::draw( const FeDrawable &drawable, const FeRenderStates &states )
{
	if ( !m_window || !m_gl_ctx )
		return;

	FeVector2u px = getPixelSize();
	FeVector2u log = getSize();
	if ( px.x == 0 || px.y == 0 || log.x == 0 || log.y == 0 )
		return;

	if ( !m_render_target )
		m_render_target = std::make_unique<FeWindowRenderTarget>();

	m_render_target->setSize( px );
	m_render_target->setOrtho( 0.f, static_cast<float>( log.x ), static_cast<float>( log.y ), 0.f );
	m_render_target->draw( drawable, states );
}

FeVector2u FeWindow::getSize() const
{
	int w = 0, h = 0;
	if ( m_window )
		SDL_GetWindowSize( m_window, &w, &h );
	return FeVector2u( static_cast<unsigned int>( std::max( 0, w ) ),
		static_cast<unsigned int>( std::max( 0, h ) ) );
}

FeVector2u FeWindow::getPixelSize() const
{
	int w = 0, h = 0;
	if ( m_window )
		SDL_GetWindowSizeInPixels( m_window, &w, &h );
	return FeVector2u( static_cast<unsigned int>( std::max( 0, w ) ),
		static_cast<unsigned int>( std::max( 0, h ) ) );
}

FeVector2i FeWindow::getPosition() const
{
	int x = 0, y = 0;
	if ( m_window )
		SDL_GetWindowPosition( m_window, &x, &y );
	return FeVector2i( x, y );
}

void FeWindow::setMousePosition( const FeVector2i &pos )
{
	if ( !m_window )
		return;

	if ( SDL_GetWindowRelativeMouseMode( m_window ) )
		m_rel_mouse_pos = pos;
	else
		SDL_WarpMouseInWindow( m_window, static_cast<float>( pos.x ), static_cast<float>( pos.y ) );
}

void FeWindow::setKeyRepeatEnabled( bool enabled )
{
	m_key_repeat = enabled;
}

void FeWindow::startTextInput()
{
	if ( m_window )
		SDL_StartTextInput( m_window );
}

void FeWindow::stopTextInput()
{
	if ( m_window )
		SDL_StopTextInput( m_window );
}

void FeWindow::mark_closed()
{
	m_is_open = false;
	FeEvent ev;
	ev.type = FeEvent::Closed;
	m_pending_events.push_back( ev );
}

bool FeWindow::is_wayland_disconnected() const
{
#if defined(__linux__) && defined(USE_WAYLAND_CLIENT)
	if ( !m_window || !is_wayland_video_driver() )
		return false;

	struct wl_display *display = static_cast<struct wl_display *>(
		SDL_GetPointerProperty(
			SDL_GetWindowProperties( m_window ),
			SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER,
			NULL ) );
	if ( !display )
		return false;

	if ( wl_display_get_error( display ) != 0 )
		return true;

	const int fd = wl_display_get_fd( display );
	if ( fd >= 0 )
	{
		struct pollfd pfd;
		pfd.fd = fd;
		pfd.events = 0;
		pfd.revents = 0;
		int ret = 0;
		do
		{
			ret = poll( &pfd, 1, 0 );
		}
		while ( ret < 0 && errno == EINTR );

		if ( ret < 0 || ( pfd.revents & ( POLLHUP | POLLERR | POLLNVAL ) ) != 0 )
			return true;
	}
#endif
	return false;
}

void FeWindow::pump_sdl_events()
{
	SDL_Event sdl_ev;
	while ( m_pending_events.empty() && SDL_PollEvent( &sdl_ev ) )
	{
		switch ( sdl_ev.type )
		{
		case SDL_EVENT_QUIT:
			mark_closed();
			break;

		case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
		case SDL_EVENT_WINDOW_DESTROYED:
			if ( m_window && sdl_ev.window.windowID == SDL_GetWindowID( m_window ) )
				mark_closed();
			break;

		case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
			if ( m_window && sdl_ev.window.windowID == SDL_GetWindowID( m_window ) )
			{
				FeEvent ev;
				ev.type = FeEvent::Resized;
				ev.size.width = static_cast<unsigned int>( std::max( 0, sdl_ev.window.data1 ) );
				ev.size.height = static_cast<unsigned int>( std::max( 0, sdl_ev.window.data2 ) );
				m_pending_events.push_back( ev );
			}
			break;

		case SDL_EVENT_WINDOW_FOCUS_GAINED:
			if ( m_window && sdl_ev.window.windowID == SDL_GetWindowID( m_window ) )
			{
				FeEvent ev;
				ev.type = FeEvent::GainedFocus;
				m_pending_events.push_back( ev );
			}
			break;

		case SDL_EVENT_WINDOW_FOCUS_LOST:
			if ( m_window && sdl_ev.window.windowID == SDL_GetWindowID( m_window ) )
			{
				m_fes.reset_input_state();
				FeJoystick::reset_axis_state();
				FeEvent ev;
				ev.type = FeEvent::LostFocus;
				m_pending_events.push_back( ev );
			}
			break;

		case SDL_EVENT_KEY_DOWN:
		case SDL_EVENT_KEY_UP:
			{
				const bool is_down = ( sdl_ev.type == SDL_EVENT_KEY_DOWN );
				if ( is_down && sdl_ev.key.repeat && !m_key_repeat )
					break;

				FeEvent ev;
				ev.type = is_down ? FeEvent::KeyPressed : FeEvent::KeyReleased;
				ev.key.code = FeKey::from_sdl_keycode( sdl_ev.key.key );
				ev.key.alt = ( sdl_ev.key.mod & SDL_KMOD_ALT ) != 0;
				ev.key.control = ( sdl_ev.key.mod & SDL_KMOD_CTRL ) != 0;
				ev.key.shift = ( sdl_ev.key.mod & SDL_KMOD_SHIFT ) != 0;
				ev.key.system = ( sdl_ev.key.mod & SDL_KMOD_GUI ) != 0;
				m_pending_events.push_back( ev );

				// Wayland text-input does not emit SDL_EVENT_TEXT_INPUT for Backspace
				if ( is_down && ( sdl_ev.key.key == SDLK_BACKSPACE )
					&& m_window && SDL_TextInputActive( m_window ) )
				{
					FeEvent tev;
					tev.type = FeEvent::TextEntered;
					tev.text.unicode = 8;
					m_pending_events.push_back( tev );
				}
			}
			break;

		case SDL_EVENT_TEXT_INPUT:
			if ( sdl_ev.text.text )
			{
				std::u32string u32 = FeUtf::utf8_to_utf32( sdl_ev.text.text );
				for ( char32_t cp : u32 )
				{
					FeEvent ev;
					ev.type = FeEvent::TextEntered;
					ev.text.unicode = static_cast<uint32_t>( cp );
					m_pending_events.push_back( ev );
				}
			}
			break;

		case SDL_EVENT_MOUSE_MOTION:
			if ( sdl_ev.motion.which != SDL_TOUCH_MOUSEID )
			{
				FeEvent ev;
				ev.type = FeEvent::MouseMoved;
				ev.mouseMove.xrel = static_cast<int>( sdl_ev.motion.xrel );
				ev.mouseMove.yrel = static_cast<int>( sdl_ev.motion.yrel );

				if ( m_window && SDL_GetWindowRelativeMouseMode( m_window ) )
				{
					m_rel_mouse_pos.x += ev.mouseMove.xrel;
					m_rel_mouse_pos.y += ev.mouseMove.yrel;
					ev.mouseMove.x = m_rel_mouse_pos.x;
					ev.mouseMove.y = m_rel_mouse_pos.y;
				}
				else
				{
					ev.mouseMove.x = static_cast<int>( sdl_ev.motion.x );
					ev.mouseMove.y = static_cast<int>( sdl_ev.motion.y );
				}
				m_pending_events.push_back( ev );
			}
			break;

		case SDL_EVENT_MOUSE_BUTTON_DOWN:
		case SDL_EVENT_MOUSE_BUTTON_UP:
			if ( sdl_ev.button.which != SDL_TOUCH_MOUSEID )
			{
				int btn = -1;
				switch ( sdl_ev.button.button )
				{
				case SDL_BUTTON_LEFT:   btn = FeMouse::Left; break;
				case SDL_BUTTON_RIGHT:  btn = FeMouse::Right; break;
				case SDL_BUTTON_MIDDLE: btn = FeMouse::Middle; break;
				case SDL_BUTTON_X1:     btn = FeMouse::XButton1; break;
				case SDL_BUTTON_X2:     btn = FeMouse::XButton2; break;
				default: break;
				}
				if ( btn >= 0 )
				{
					FeEvent ev;
					ev.type = ( sdl_ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN )
						? FeEvent::MouseButtonPressed : FeEvent::MouseButtonReleased;
					ev.mouseButton.button = btn;
					ev.mouseButton.x = static_cast<int>( sdl_ev.button.x );
					ev.mouseButton.y = static_cast<int>( sdl_ev.button.y );
					m_pending_events.push_back( ev );
				}
			}
			break;

		case SDL_EVENT_MOUSE_WHEEL:
			if ( sdl_ev.wheel.which != SDL_TOUCH_MOUSEID )
			{
				float dy = sdl_ev.wheel.y;
				if ( sdl_ev.wheel.direction == SDL_MOUSEWHEEL_FLIPPED )
					dy = -dy;

				if ( dy != 0.f )
				{
					FeEvent ev;
					ev.type = FeEvent::MouseWheelMoved;
					ev.mouseWheel.delta = ( dy > 0.f ) ? 1 : -1;
					ev.mouseWheel.x = static_cast<int>( sdl_ev.wheel.mouse_x );
					ev.mouseWheel.y = static_cast<int>( sdl_ev.wheel.mouse_y );
					m_pending_events.push_back( ev );
				}
			}
			break;

		case SDL_EVENT_FINGER_DOWN:
		case SDL_EVENT_FINGER_MOTION:
		case SDL_EVENT_FINGER_UP:
			{
				FeVector2u ws = getSize();
				FeEvent ev;
				if ( sdl_ev.type == SDL_EVENT_FINGER_DOWN )
					ev.type = FeEvent::TouchBegan;
				else if ( sdl_ev.type == SDL_EVENT_FINGER_MOTION )
					ev.type = FeEvent::TouchMoved;
				else
					ev.type = FeEvent::TouchEnded;

				ev.touch.finger = static_cast<unsigned int>( sdl_ev.tfinger.fingerID );
				ev.touch.x = static_cast<int>( sdl_ev.tfinger.x * static_cast<float>( ws.x ) );
				ev.touch.y = static_cast<int>( sdl_ev.tfinger.y * static_cast<float>( ws.y ) );
				m_pending_events.push_back( ev );
			}
			break;

		case SDL_EVENT_JOYSTICK_ADDED:
			{
				bool is_new = false;
				int slot = FeJoystick::add_device( sdl_ev.jdevice.which, &is_new );
				if ( ( slot >= 0 ) && is_new )
				{
					FeEvent ev;
					ev.type = FeEvent::JoystickConnected;
					ev.joystickConnect.joystickId = static_cast<unsigned int>( slot );
					m_pending_events.push_back( ev );
				}
			}
			break;

		case SDL_EVENT_JOYSTICK_REMOVED:
			{
				int slot = FeJoystick::remove_device( sdl_ev.jdevice.which );
				if ( slot >= 0 )
				{
					FeEvent ev;
					ev.type = FeEvent::JoystickDisconnected;
					ev.joystickConnect.joystickId = static_cast<unsigned int>( slot );
					m_pending_events.push_back( ev );
				}
			}
			break;

		case SDL_EVENT_JOYSTICK_AXIS_MOTION:
			FeJoystick::translate_axis( sdl_ev.jaxis.which, sdl_ev.jaxis.axis,
				sdl_ev.jaxis.value, m_pending_events );
			break;

		case SDL_EVENT_JOYSTICK_HAT_MOTION:
			FeJoystick::translate_hat( sdl_ev.jhat.which, sdl_ev.jhat.hat,
				sdl_ev.jhat.value, m_pending_events );
			break;

		case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
		case SDL_EVENT_JOYSTICK_BUTTON_UP:
			FeJoystick::translate_button( sdl_ev.jbutton.which, sdl_ev.jbutton.button,
				( sdl_ev.type == SDL_EVENT_JOYSTICK_BUTTON_DOWN ), m_pending_events );
			break;

		default:
			break;
		}
	}

	if ( m_is_open && is_wayland_disconnected() )
	{
		FeDebug() << "Wayland display disconnected; closing window" << std::endl;
		mark_closed();
	}
}

bool FeWindow::pollEvent( FeEvent &e )
{
	if ( !m_window )
		return false;

	if ( m_pending_events.empty() )
		pump_sdl_events();

	if ( m_pending_events.empty() )
		return false;

	e = m_pending_events.front();
	m_pending_events.erase( m_pending_events.begin() );
	return true;
}
