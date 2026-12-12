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

#include "fe_audio.hpp"
#include "fe_base.hpp"
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_init.h>
#include <algorithm>
#include <chrono>

std::mutex FeAudioDevice::m_mutex;
SDL_AudioDeviceID FeAudioDevice::m_device_id = 0;
bool FeAudioDevice::m_sdl_audio_init = false;
bool FeAudioDevice::m_released = false;
std::vector<FeAudioStreamer *> FeAudioDevice::m_streams;

static bool init_sdl_audio_subsystem( bool &sdl_audio_init )
{
	if ( sdl_audio_init )
		return true;

	// Ensure SDL does not install SIGINT/SIGTERM handlers if audio initializes SDL before FeWindow.
	SDL_SetHint( SDL_HINT_NO_SIGNAL_HANDLERS, "1" );
	if ( !SDL_InitSubSystem( SDL_INIT_AUDIO ) )
	{
		FeLog() << "Error initializing SDL audio subsystem: " << SDL_GetError() << std::endl;
		return false;
	}

	sdl_audio_init = true;
	return true;
}

FeAudioDevice::FeAudioDevice()
{
	std::lock_guard<std::mutex> lock( m_mutex );
	if ( !init_sdl_audio_subsystem( m_sdl_audio_init ) )
		return;

	if ( !m_released )
		ensure_open_locked();
}

FeAudioDevice::~FeAudioDevice()
{
	std::lock_guard<std::mutex> lock( m_mutex );
	for ( FeAudioStreamer *s : m_streams )
	{
		if ( s )
			s->unbind_from_device();
	}

	if ( m_device_id != 0 )
	{
		SDL_CloseAudioDevice( m_device_id );
		m_device_id = 0;
	}

	if ( m_sdl_audio_init )
	{
		SDL_QuitSubSystem( SDL_INIT_AUDIO );
		m_sdl_audio_init = false;
	}
}

void FeAudioDevice::ensure_open_locked()
{
	if ( m_device_id != 0 )
		return;

	if ( !init_sdl_audio_subsystem( m_sdl_audio_init ) )
		return;

	m_device_id = SDL_OpenAudioDevice( SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr );
	if ( m_device_id == 0 )
	{
		FeLog() << "Error opening SDL audio playback device: " << SDL_GetError() << std::endl;
	}
}

SDL_AudioDeviceID FeAudioDevice::get_device_id()
{
	std::lock_guard<std::mutex> lock( m_mutex );
	if ( m_released )
		return 0;

	ensure_open_locked();
	return m_device_id;
}

bool FeAudioDevice::is_released()
{
	std::lock_guard<std::mutex> lock( m_mutex );
	return m_released;
}

void FeAudioDevice::release_audio( bool release )
{
	std::vector<FeAudioStreamer *> streams_copy;
	SDL_AudioDeviceID dev = 0;

	{
		std::lock_guard<std::mutex> lock( m_mutex );
		if ( m_released == release )
			return;

		m_released = release;
		streams_copy = m_streams;

		if ( release )
		{
			dev = m_device_id;
			m_device_id = 0;
		}
		else
		{
			ensure_open_locked();
			dev = m_device_id;
		}
	}

	if ( release )
	{
		for ( FeAudioStreamer *s : streams_copy )
		{
			if ( s )
				s->unbind_from_device();
		}

		if ( dev != 0 )
			SDL_CloseAudioDevice( dev );
	}
	else if ( dev != 0 )
	{
		for ( FeAudioStreamer *s : streams_copy )
		{
			if ( s )
				s->bind_to_device( dev );
		}
	}
}

void FeAudioDevice::register_stream( FeAudioStreamer *stream )
{
	std::lock_guard<std::mutex> lock( m_mutex );
	if ( std::find( m_streams.begin(), m_streams.end(), stream ) == m_streams.end() )
		m_streams.push_back( stream );
}

void FeAudioDevice::unregister_stream( FeAudioStreamer *stream )
{
	std::lock_guard<std::mutex> lock( m_mutex );
	m_streams.erase( std::remove( m_streams.begin(), m_streams.end(), stream ), m_streams.end() );
}

//
// FeAudioStreamer
//

FeAudioStreamer::FeAudioStreamer()
	: m_stream( nullptr ),
	m_channel_count( 0 ),
	m_sample_rate( 0 ),
	m_target_buffer_bytes( 0 ),
	m_status( Stopped ),
	m_streaming( false ),
	m_signal_stop( false ),
	m_loop( false ),
	m_released( false ),
	m_volume( 100.0f ),
	m_pitch( 1.0f ),
	m_position( 0.0f, 0.0f, 0.0f )
{
	FeAudioDevice::register_stream( this );
}

FeAudioStreamer::~FeAudioStreamer()
{
	stop();
	FeAudioDevice::unregister_stream( this );
	destroy_stream();
}

void FeAudioStreamer::destroy_stream()
{
	std::lock_guard<std::mutex> lock( m_stream_mutex );
	if ( m_stream )
	{
		SDL_UnbindAudioStream( m_stream );
		SDL_DestroyAudioStream( m_stream );
		m_stream = nullptr;
	}
}

void FeAudioStreamer::initialize( unsigned int channelCount, unsigned int sampleRate )
{
	stop();
	destroy_stream();

	if ( channelCount == 0 || sampleRate == 0 )
		return;

	m_channel_count = channelCount;
	m_sample_rate = sampleRate;
	// Keep ~150ms of S16 PCM queued in SDL_AudioStream
	m_target_buffer_bytes = static_cast<int>(
		( static_cast<uint64_t>( sampleRate ) * channelCount * sizeof( int16_t ) * 150 ) / 1000 );
	if ( m_target_buffer_bytes < 4096 )
		m_target_buffer_bytes = 4096;

	SDL_AudioSpec src_spec;
	src_spec.format = SDL_AUDIO_S16;
	src_spec.channels = static_cast<int>( channelCount );
	src_spec.freq = static_cast<int>( sampleRate );

	SDL_AudioStream *stream = SDL_CreateAudioStream( &src_spec, nullptr );
	if ( !stream )
	{
		FeLog() << "Error creating SDL_AudioStream: " << SDL_GetError() << std::endl;
		return;
	}

	float clamped_vol = std::max( 0.0f, std::min( 100.0f, m_volume ) );
	SDL_SetAudioStreamGain( stream, clamped_vol / 100.0f );
	if ( m_pitch > 0.0f )
		SDL_SetAudioStreamFrequencyRatio( stream, m_pitch );

	{
		std::lock_guard<std::mutex> lock( m_stream_mutex );
		m_stream = stream;
	}

	if ( !m_released && !FeAudioDevice::is_released() )
	{
		SDL_AudioDeviceID dev = FeAudioDevice::get_device_id();
		if ( dev != 0 )
			bind_to_device( dev );
	}
}

void FeAudioStreamer::bind_to_device( SDL_AudioDeviceID dev )
{
	std::lock_guard<std::mutex> lock( m_stream_mutex );
	if ( m_stream && dev != 0 && !m_released )
		SDL_BindAudioStream( dev, m_stream );
}

void FeAudioStreamer::unbind_from_device()
{
	std::lock_guard<std::mutex> lock( m_stream_mutex );
	if ( m_stream )
		SDL_UnbindAudioStream( m_stream );
}

void FeAudioStreamer::play()
{
	if ( m_released || FeAudioDevice::is_released() )
		return;

	{
		std::lock_guard<std::mutex> lock( m_stream_mutex );
		if ( !m_stream )
			return;
	}

	Status cur = m_status.load();
	if ( cur == Playing )
		return;

	if ( cur == Paused )
	{
		SDL_AudioDeviceID dev = FeAudioDevice::get_device_id();
		if ( dev != 0 )
			bind_to_device( dev );
		m_status.store( Playing );
		m_cv.notify_all();
		return;
	}

	// cur == Stopped: ensure any previous finished feeder thread is joined
	if ( m_thread.joinable() )
		m_thread.join();

	{
		std::lock_guard<std::mutex> lock( m_stream_mutex );
		if ( m_stream )
			SDL_ClearAudioStream( m_stream );
	}

	SDL_AudioDeviceID dev = FeAudioDevice::get_device_id();
	if ( dev != 0 )
		bind_to_device( dev );

	m_signal_stop.store( false );
	m_streaming.store( true );
	m_status.store( Playing );
	m_thread = std::thread( &FeAudioStreamer::stream_thread, this );
}

void FeAudioStreamer::pause()
{
	if ( m_status.load() != Playing )
		return;

	unbind_from_device();
	m_status.store( Paused );
	m_cv.notify_all();
}

void FeAudioStreamer::signal_stop()
{
	m_signal_stop.store( true );
	m_streaming.store( false );
	m_cv.notify_all();
}

void FeAudioStreamer::stop()
{
	signal_stop();

	if ( m_thread.joinable() )
		m_thread.join();

	{
		std::lock_guard<std::mutex> lock( m_stream_mutex );
		if ( m_stream )
			SDL_ClearAudioStream( m_stream );
	}

	m_status.store( Stopped );
}

FeAudioStreamer::Status FeAudioStreamer::getStatus() const
{
	return m_status.load();
}

void FeAudioStreamer::setVolume( float volume )
{
	m_volume = volume;
	float clamped = std::max( 0.0f, std::min( 100.0f, volume ) );

	std::lock_guard<std::mutex> lock( m_stream_mutex );
	if ( m_stream )
		SDL_SetAudioStreamGain( m_stream, clamped / 100.0f );
}

float FeAudioStreamer::getVolume() const
{
	return m_volume;
}

void FeAudioStreamer::setPitch( float pitch )
{
	if ( pitch <= 0.0f )
		return;

	m_pitch = pitch;

	std::lock_guard<std::mutex> lock( m_stream_mutex );
	if ( m_stream )
		SDL_SetAudioStreamFrequencyRatio( m_stream, pitch );
}

float FeAudioStreamer::getPitch() const
{
	return m_pitch;
}

void FeAudioStreamer::setLoop( bool loop )
{
	m_loop.store( loop );
}

bool FeAudioStreamer::getLoop() const
{
	return m_loop.load();
}

void FeAudioStreamer::setPosition( float x, float y, float z )
{
	m_position = FeVector3f( x, y, z );
}

void FeAudioStreamer::setPosition( const FeVector3f &pos )
{
	m_position = pos;
}

FeVector3f FeAudioStreamer::getPosition() const
{
	return m_position;
}

void FeAudioStreamer::release_audio( bool release )
{
	if ( release )
	{
		stop();
		unbind_from_device();
		m_released.store( true );
	}
	else
	{
		m_released.store( false );
		if ( !FeAudioDevice::is_released() )
		{
			SDL_AudioDeviceID dev = FeAudioDevice::get_device_id();
			if ( dev != 0 )
				bind_to_device( dev );
		}
	}
}

void FeAudioStreamer::stream_thread()
{
	bool eof_reached = false;

	while ( m_streaming.load() && !m_signal_stop.load() )
	{
		if ( m_status.load() == Paused )
		{
			std::unique_lock<std::mutex> lock( m_stream_mutex );
			m_cv.wait_for( lock, std::chrono::milliseconds( 20 ), [this]() {
				return !m_streaming.load() || m_signal_stop.load() || m_status.load() != Paused;
			} );
			continue;
		}

		int queued = 0;
		{
			std::lock_guard<std::mutex> lock( m_stream_mutex );
			if ( !m_stream )
				break;
			queued = SDL_GetAudioStreamQueued( m_stream );
		}

		if ( !eof_reached && queued < m_target_buffer_bytes )
		{
			Chunk data{ nullptr, 0 };
			bool has_data = onGetData( data );

			if ( !has_data && m_loop.load() && !m_signal_stop.load() )
			{
				onSeek( FeTime::Zero );
				has_data = onGetData( data );
			}

			if ( has_data && data.samples && data.sampleCount > 0 )
			{
				std::lock_guard<std::mutex> lock( m_stream_mutex );
				if ( m_stream )
				{
					SDL_PutAudioStreamData(
						m_stream,
						data.samples,
						static_cast<int>( data.sampleCount * sizeof( int16_t ) ) );
				}
				continue;
			}
			else if ( !has_data )
			{
				eof_reached = true;
				std::lock_guard<std::mutex> lock( m_stream_mutex );
				if ( m_stream )
					SDL_FlushAudioStream( m_stream );
			}
		}

		if ( eof_reached )
		{
			int remaining = 0;
			{
				std::lock_guard<std::mutex> lock( m_stream_mutex );
				if ( m_stream )
					remaining = SDL_GetAudioStreamQueued( m_stream );
			}

			if ( remaining <= 0 )
				break;
		}

		std::unique_lock<std::mutex> lock( m_stream_mutex );
		m_cv.wait_for( lock, std::chrono::milliseconds( 15 ), [this]() {
			return !m_streaming.load() || m_signal_stop.load();
		} );
	}

	m_streaming.store( false );
	m_status.store( Stopped );
}
