/*
 *
 *  Attract-Mode frontend
 *  Copyright (C) 2013 Andrew Mickelson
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

#include "fe_sound.hpp"
#include "fe_settings.hpp"
#include "fe_present.hpp"
#include "fe_util.hpp"
#include "fe_file.hpp"
#include "zip.hpp"
#include <iostream>
#include <cstring>
#include <algorithm>

#ifdef NO_MOVIE
FeWavStream::FeWavStream()
	: m_pcm_data( nullptr ),
	m_pcm_samples( 0 ),
	m_pcm_pos( 0 ),
	m_channel_count( 0 ),
	m_sample_rate( 0 )
{
}

FeWavStream::~FeWavStream()
{
	FeAudioStreamer::stop();
	clear_pcm();
}

void FeWavStream::clear_pcm()
{
	if ( m_pcm_data )
	{
		SDL_free( m_pcm_data );
		m_pcm_data = nullptr;
	}
	m_pcm_samples = 0;
	m_pcm_pos = 0;
	m_channel_count = 0;
	m_sample_rate = 0;
}

bool FeWavStream::openFromStream( FeInputStream &stream )
{
	FeAudioStreamer::stop();
	clear_pcm();

	int64_t size = stream.getSize();
	if ( size <= 0 )
		return false;

	std::vector<uint8_t> raw( static_cast<size_t>( size ) );
	stream.seek( 0 );
	int64_t total_read = 0;
	while ( total_read < size )
	{
		int64_t r = stream.read( raw.data() + total_read, size - total_read );
		if ( r <= 0 )
			break;
		total_read += r;
	}

	if ( total_read <= 0 )
		return false;

	SDL_IOStream *io = SDL_IOFromConstMem( raw.data(), static_cast<size_t>( total_read ) );
	if ( !io )
		return false;

	SDL_AudioSpec spec{};
	Uint8 *wav_buf = nullptr;
	Uint32 wav_len = 0;
	if ( !SDL_LoadWAV_IO( io, true, &spec, &wav_buf, &wav_len ) )
		return false;

	if ( spec.format != SDL_AUDIO_S16 )
	{
		SDL_AudioSpec dst_spec = spec;
		dst_spec.format = SDL_AUDIO_S16;

		Uint8 *converted_buf = nullptr;
		int converted_len = 0;
		bool ok = SDL_ConvertAudioSamples(
			&spec, wav_buf, static_cast<int>( wav_len ),
			&dst_spec, &converted_buf, &converted_len );

		SDL_free( wav_buf );
		if ( !ok || !converted_buf || converted_len <= 0 )
		{
			if ( converted_buf )
				SDL_free( converted_buf );
			return false;
		}

		m_pcm_data = reinterpret_cast<int16_t *>( converted_buf );
		m_pcm_samples = static_cast<size_t>( converted_len ) / sizeof( int16_t );
	}
	else
	{
		m_pcm_data = reinterpret_cast<int16_t *>( wav_buf );
		m_pcm_samples = static_cast<size_t>( wav_len ) / sizeof( int16_t );
	}

	m_channel_count = static_cast<unsigned int>( spec.channels );
	m_sample_rate = static_cast<unsigned int>( spec.freq );
	m_pcm_pos = 0;

	initialize( m_channel_count, m_sample_rate );
	return true;
}

void FeWavStream::stop()
{
	FeAudioStreamer::stop();
	m_pcm_pos = 0;
}

FeTime FeWavStream::get_duration() const
{
	if ( m_sample_rate == 0 || m_channel_count == 0 )
		return FeTime::Zero;
	double secs = static_cast<double>( m_pcm_samples )
		/ ( static_cast<double>( m_sample_rate ) * static_cast<double>( m_channel_count ) );
	return fe_seconds( static_cast<float>( secs ) );
}

FeTime FeWavStream::get_time() const
{
	if ( m_sample_rate == 0 || m_channel_count == 0 )
		return FeTime::Zero;
	double secs = static_cast<double>( m_pcm_pos )
		/ ( static_cast<double>( m_sample_rate ) * static_cast<double>( m_channel_count ) );
	return fe_seconds( static_cast<float>( secs ) );
}

bool FeWavStream::onGetData( Chunk &data )
{
	if ( !m_pcm_data || m_pcm_pos >= m_pcm_samples )
		return false;

	size_t chunk_samples = static_cast<size_t>( m_sample_rate ) * m_channel_count / 20; // ~50ms
	if ( chunk_samples < 1024 )
		chunk_samples = 1024;

	size_t avail = m_pcm_samples - m_pcm_pos;
	size_t count = std::min( chunk_samples, avail );

	data.samples = m_pcm_data + m_pcm_pos;
	data.sampleCount = count;
	m_pcm_pos += count;
	return true;
}

void FeWavStream::onSeek( FeTime timeOffset )
{
	if ( m_sample_rate == 0 || m_channel_count == 0 )
	{
		m_pcm_pos = 0;
		return;
	}

	size_t frame_offset = static_cast<size_t>(
		std::max( 0.0f, timeOffset.asSeconds() ) * static_cast<float>( m_sample_rate ) );
	size_t sample_offset = frame_offset * m_channel_count;
	m_pcm_pos = std::min( sample_offset, m_pcm_samples );
}
#endif

FeSoundSystem::FeSoundSystem( FeSettings *fes )
	: m_sound( false ),
	m_music( true ),
	m_fes( fes ),
	m_current_sound( FeInputMap::LAST_COMMAND )
{
}

FeSoundSystem::~FeSoundSystem()
{
}

FeSound &FeSoundSystem::get_ambient_sound()
{
	return m_music;
}

void FeSoundSystem::sound_event( FeInputMap::Command c )
{
	if ( m_fes->get_play_volume( FeSoundInfo::Sound ) <= 0 )
		return;

	std::string sound;
	if ( !m_fes->get_sound_file( c, sound ) )
		return;

	if ( sound.compare( m_sound.get_file_name() ) != 0 )
		m_sound.load( "", sound );

	m_current_sound = c;
	m_sound.set_playing( true );
}

bool FeSoundSystem::is_sound_event_playing( FeInputMap::Command c )
{
	return (( m_current_sound == c ) && m_sound.get_playing() );
}

void FeSoundSystem::play_ambient()
{
	if ( m_fes->get_play_volume( FeSoundInfo::Ambient ) <= 0 )
		return;

	std::string sound;
	if ( !m_fes->get_sound_file( FeInputMap::AmbientSound, sound ) )
		return;

	if ( sound.compare( m_music.get_file_name() ) != 0 )
		m_music.load( "", sound );

	m_music.set_playing( true );
}

void FeSoundSystem::stop()
{
	m_music.set_playing( false );
}

void FeSoundSystem::tick()
{
	m_music.tick();
	m_sound.tick();
}

void FeSoundSystem::update_volumes()
{
	m_music.set_volume( m_fes->get_play_volume( FeSoundInfo::Ambient ) );
	m_sound.set_volume( m_fes->get_play_volume( FeSoundInfo::Sound ) );
}

void FeSoundSystem::release_audio( bool state )
{
	m_music.release_audio( state );
	m_sound.release_audio( state );
}

FeSound::FeSound( bool loop )
	: m_stream( NULL ),
#ifdef NO_MOVIE
	m_sound(),
#else
	m_sound( FeMedia::Audio ),
#endif
	m_play_state( false )
{
	// default to no looping for script sounds
	m_sound.setLoop( loop );
}

FeSound::~FeSound()
{
	if ( m_stream )
		delete m_stream;
}

void FeSound::release_audio( bool state )
{
	// fix our state if sound is being stopped...
	if ( state )
		set_playing( false );

	m_sound.release_audio( state );
}

void FeSound::tick()
{
#ifndef NO_MOVIE
	if ( m_play_state )
		m_sound.tick();
#endif
}

void FeSound::load( const std::string &path, const std::string &fn )
{
	if ( m_stream )
	{
		delete m_stream;
		m_stream = NULL;
	}

	if ( is_supported_archive( path ) )
	{
#ifndef NO_MOVIE
		if ( !m_sound.open( path, fn ) )
		{
			FeLog() << "Error loading sound file from archive: "
				<< path << " (" << fn << ")" << std::endl;
			m_file_name = "";
			return;
		}
#else
		FeZipStream *zip = new FeZipStream( path );
		m_stream = zip;

		if ( !zip->open( fn ) )
		{
			FeLog() << "Error loading sound file from archive: "
				<< path << " (" << fn << ")" << std::endl;
			m_file_name = "";
			return;
		}

		if ( !m_sound.openFromStream( *m_stream ) )
		{
			FeLog() << "Error loading sound file: " << fn
				<< std::endl;
			m_file_name = "";
			return;
		}
#endif

		m_file_name = path + "|" + fn;
	}
	else
	{
		std::string file_to_load = path + fn;

#ifndef NO_MOVIE
		if ( !m_sound.open( "", file_to_load ) )
		{
			FeLog() << "Error loading sound file: " << file_to_load << std::endl;
			m_file_name = "";
			return;
		}
#else
		FeFileInputStream *fs = new FeFileInputStream( file_to_load );
		m_stream = fs;

		if ( !m_sound.openFromStream( *m_stream ) )
		{
			FeLog() << "Error loading sound file: " << file_to_load << std::endl;
			m_file_name = "";
			return;
		}
#endif

		m_file_name = file_to_load;
	}
}

void FeSound::set_file_name( const char *n )
{
	std::string path;
	std::string filename = n;

	// Test for sound from an archive
	// format of filename is "<archivename>|<filename>"
	//
	size_t pos = filename.find( "|" );
	if ( pos != std::string::npos )
	{
		path = filename.substr( 0, pos );
		filename = filename.substr( pos+1 );
	}


	load_from_archive( path.c_str(), filename.c_str() );
}

void FeSound::load_from_archive( const char *a, const char *n )
{
	std::string fn = clean_path( n );
	if ( fn.empty() )
	{
		m_file_name = "";
		return;
	}

	std::string path;

	if ( a && ( strlen( a ) > 0 ) )
		path = clean_path( a );
	else if ( is_relative_path( fn ) )
		path = FePresent::script_get_base_path();

	load( path, fn );
}

const char *FeSound::get_file_name()
{
	return m_file_name.c_str();
}

void FeSound::set_volume( int v )
{
	m_sound.setVolume( v );
}

void FeSound::set_playing( bool flag )
{
	m_play_state = flag;

	// calling stop will reset to the beginning (if sound has previously been played)
	//
	m_sound.stop();

	if ( m_play_state == true )
		m_sound.play();
}

bool FeSound::get_playing()
{
	return ( m_sound.getStatus() == FeAudioStreamer::Playing );
}

float FeSound::get_pitch()
{
	return m_sound.getPitch();
}

void FeSound::set_pitch( float p )
{
	m_sound.setPitch( p );
}

bool FeSound::get_loop()
{
	return m_sound.getLoop();
}

void FeSound::set_loop( bool loop )
{
	m_sound.setLoop( loop );
}

float FeSound::get_x()
{
	return m_sound.getPosition().x;
}

float FeSound::get_y()
{
	return m_sound.getPosition().y;
}

float FeSound::get_z()
{
	return m_sound.getPosition().z;
}

void FeSound::set_x( float v )
{
	m_sound.setPosition( FeVector3f( v, get_y(), get_z() ) );
}

void FeSound::set_y( float v )
{
	m_sound.setPosition( FeVector3f( get_x(), v, get_z() ) );
}

void FeSound::set_z( float v )
{
	m_sound.setPosition( FeVector3f( get_x(), get_y(), v ) );
}

int FeSound::get_duration()
{
	return m_sound.get_duration().asMilliseconds();
}

int FeSound::get_time()
{
#ifndef NO_MOVIE
	return m_sound.get_video_time().asMilliseconds();
#else
	return m_sound.get_time().asMilliseconds();
#endif
}

const char *FeSound::get_metadata( const char *tag )
{
#ifndef NO_MOVIE
	return m_sound.get_metadata( tag );
#else
	return "";
#endif
}
