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

#ifndef FE_FILE_HPP
#define FE_FILE_HPP

#include <cstdint>
#include <cstdio>
#include <string>

class FeInputStream
{
public:
	virtual ~FeInputStream() = default;

	virtual int64_t read( void *data, int64_t size ) = 0;
	virtual int64_t seek( int64_t position ) = 0;
	virtual int64_t tell() = 0;
	virtual int64_t getSize() = 0;
};

class FeFileInputStream : public FeInputStream
{
public:
	FeFileInputStream( const std::string &fn );
	~FeFileInputStream() override;

	int64_t read( void *data, int64_t size ) override;
	int64_t seek( int64_t pos ) override;
	int64_t tell() override;
	int64_t getSize() override;

private:
	FILE *m_file;
};

#endif
