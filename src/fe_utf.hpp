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

#ifndef FE_UTF_HPP
#define FE_UTF_HPP

#include <cstdint>
#include <string>
#include <string_view>

namespace FeUtf
{

template <typename InIt>
InIt decode_utf8_next( InIt begin, InIt end, char32_t &out_cp, char32_t replacement = 0 )
{
	const uint8_t c0 = static_cast<uint8_t>( *begin++ );
	if ( c0 < 0x80 )
	{
		out_cp = c0;
		return begin;
	}

	int trailing = 0;
	char32_t cp = 0;
	char32_t min_cp = 0;

	if ( ( c0 & 0xE0 ) == 0xC0 )
	{
		trailing = 1;
		cp = c0 & 0x1F;
		min_cp = 0x80;
	}
	else if ( ( c0 & 0xF0 ) == 0xE0 )
	{
		trailing = 2;
		cp = c0 & 0x0F;
		min_cp = 0x800;
	}
	else if ( ( c0 & 0xF8 ) == 0xF0 )
	{
		trailing = 3;
		cp = c0 & 0x07;
		min_cp = 0x10000;
	}
	else
	{
		out_cp = replacement;
		return begin;
	}

	for ( int i = 0; i < trailing; ++i )
	{
		if ( begin == end )
		{
			out_cp = replacement;
			return begin;
		}
		const uint8_t cx = static_cast<uint8_t>( *begin );
		if ( ( cx & 0xC0 ) != 0x80 )
		{
			out_cp = replacement;
			return begin;
		}
		++begin;
		cp = ( cp << 6 ) | ( cx & 0x3F );
	}

	if ( cp < min_cp || cp > 0x10FFFF || ( cp >= 0xD800 && cp <= 0xDFFF ) )
		out_cp = replacement;
	else
		out_cp = cp;

	return begin;
}

template <typename OutIt>
OutIt encode_utf8( char32_t cp, OutIt out )
{
	if ( cp > 0x10FFFF || ( cp >= 0xD800 && cp <= 0xDFFF ) )
		return out;

	if ( cp < 0x80 )
	{
		*out++ = static_cast<char>( cp );
	}
	else if ( cp < 0x800 )
	{
		*out++ = static_cast<char>( 0xC0 | ( cp >> 6 ) );
		*out++ = static_cast<char>( 0x80 | ( cp & 0x3F ) );
	}
	else if ( cp < 0x10000 )
	{
		*out++ = static_cast<char>( 0xE0 | ( cp >> 12 ) );
		*out++ = static_cast<char>( 0x80 | ( ( cp >> 6 ) & 0x3F ) );
		*out++ = static_cast<char>( 0x80 | ( cp & 0x3F ) );
	}
	else
	{
		*out++ = static_cast<char>( 0xF0 | ( cp >> 18 ) );
		*out++ = static_cast<char>( 0x80 | ( ( cp >> 12 ) & 0x3F ) );
		*out++ = static_cast<char>( 0x80 | ( ( cp >> 6 ) & 0x3F ) );
		*out++ = static_cast<char>( 0x80 | ( cp & 0x3F ) );
	}
	return out;
}

inline std::u32string utf8_to_utf32( std::string_view input )
{
	std::u32string result;
	result.reserve( input.size() );
	auto it = input.begin();
	while ( it != input.end() )
	{
		char32_t cp = 0;
		it = decode_utf8_next( it, input.end(), cp, 0 );
		if ( cp != 0 || *( it - 1 ) == '\0' )
			result.push_back( cp );
	}
	return result;
}

inline std::string utf32_to_utf8( const std::u32string &input )
{
	std::string result;
	result.reserve( input.size() );
	for ( char32_t cp : input )
	{
		char buf[4];
		char *end = encode_utf8( cp, buf );
		result.append( buf, static_cast<size_t>( end - buf ) );
	}
	return result;
}

inline std::wstring utf8_to_wide( std::string_view input )
{
	std::wstring result;
	result.reserve( input.size() );
	auto it = input.begin();
	while ( it != input.end() )
	{
		char32_t cp = 0;
		it = decode_utf8_next( it, input.end(), cp, 0 );
		if ( cp == 0 && *( it - 1 ) != '\0' )
			continue;

		if constexpr ( sizeof( wchar_t ) == 2 )
		{
			if ( cp < 0x10000 )
			{
				result.push_back( static_cast<wchar_t>( cp ) );
			}
			else
			{
				cp -= 0x10000;
				result.push_back( static_cast<wchar_t>( 0xD800 + ( cp >> 10 ) ) );
				result.push_back( static_cast<wchar_t>( 0xDC00 + ( cp & 0x3FF ) ) );
			}
		}
		else
		{
			result.push_back( static_cast<wchar_t>( cp ) );
		}
	}
	return result;
}

} // namespace FeUtf

#endif // FE_UTF_HPP
