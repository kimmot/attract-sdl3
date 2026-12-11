/*
 *
 *  Attract-Mode frontend
 *  Copyright (C) 2017 Andrew Mickelson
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

#include "fe_file.hpp"
#include "nowide/cstdio.hpp"

FeFileInputStream::FeFileInputStream( const std::string &fn )
	: m_file( NULL )
{
	m_file = nowide::fopen( fn.c_str(), "rb" );
}

FeFileInputStream::~FeFileInputStream()
{
	if ( m_file )
		fclose( m_file );
}

int64_t FeFileInputStream::read( void *data, int64_t size )
{
	if ( m_file && size >= 0 )
		return static_cast<int64_t>( fread( data, 1, static_cast<size_t>( size ), m_file ) );

	return -1;
}

int64_t FeFileInputStream::seek( int64_t pos )
{
	if ( m_file )
	{
		if ( fseek( m_file, static_cast<long>( pos ), SEEK_SET ) )
			return -1;

		return tell();
	}

	return -1;
}

int64_t FeFileInputStream::tell()
{
	if ( m_file )
		return static_cast<int64_t>( ftell( m_file ) );

	return -1;
}

int64_t FeFileInputStream::getSize()
{
	if ( m_file )
	{
		int64_t pos = tell();
		fseek( m_file, 0, SEEK_END );
		int64_t size = tell();
		seek( pos );
		return size;
	}

	return -1;
}
