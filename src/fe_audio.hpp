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

#ifndef FE_AUDIO_HPP
#define FE_AUDIO_HPP

#include "fe_time.hpp"
#include "fe_math.hpp"
#include <SDL3/SDL_audio.h>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

class FeAudioStreamer;

class FeAudioDevice
{
public:
	FeAudioDevice();
	~FeAudioDevice();

	FeAudioDevice( const FeAudioDevice & ) = delete;
	FeAudioDevice &operator=( const FeAudioDevice & ) = delete;

	static SDL_AudioDeviceID get_device_id();
	static bool is_released();
	static void release_audio( bool release );

	static void register_stream( FeAudioStreamer *stream );
	static void unregister_stream( FeAudioStreamer *stream );

private:
	static void ensure_open_locked();

	static std::mutex m_mutex;
	static SDL_AudioDeviceID m_device_id;
	static bool m_sdl_audio_init;
	static bool m_released;
	static std::vector<FeAudioStreamer *> m_streams;
};

class FeAudioStreamer
{
public:
	enum Status
	{
		Stopped,
		Paused,
		Playing
	};

	struct Chunk
	{
		const int16_t *samples;
		std::size_t sampleCount;
	};

	FeAudioStreamer();
	virtual ~FeAudioStreamer();

	FeAudioStreamer( const FeAudioStreamer & ) = delete;
	FeAudioStreamer &operator=( const FeAudioStreamer & ) = delete;

	void initialize( unsigned int channelCount, unsigned int sampleRate );

	void play();
	void pause();
	void stop();
	void signal_stop();

	Status getStatus() const;

	void setVolume( float volume );
	float getVolume() const;

	void setPitch( float pitch );
	float getPitch() const;

	void setLoop( bool loop );
	bool getLoop() const;

	void setPosition( float x, float y, float z );
	void setPosition( const FeVector3f &pos );
	FeVector3f getPosition() const;

	void release_audio( bool release );

protected:
	virtual bool onGetData( Chunk &data ) = 0;
	virtual void onSeek( FeTime timeOffset ) = 0;

private:
	friend class FeAudioDevice;

	void bind_to_device( SDL_AudioDeviceID dev );
	void unbind_from_device();
	void destroy_stream();
	void stream_thread();

	mutable std::mutex m_stream_mutex;
	std::condition_variable m_cv;
	std::thread m_thread;

	SDL_AudioStream *m_stream;
	unsigned int m_channel_count;
	unsigned int m_sample_rate;
	int m_target_buffer_bytes;

	std::atomic<Status> m_status;
	std::atomic<bool> m_streaming;
	std::atomic<bool> m_signal_stop;
	std::atomic<bool> m_loop;
	std::atomic<bool> m_released;

	float m_volume;
	float m_pitch;
	FeVector3f m_position;
};

#endif
