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

#ifndef FE_TIME_HPP
#define FE_TIME_HPP

#include <chrono>
#include <cstdint>
#include <thread>
#include <type_traits>

class FeTime
{
public:
	constexpr FeTime() noexcept : m_microseconds( 0 ) {}

	static constexpr FeTime fromMicroseconds( int64_t us ) noexcept
	{
		return FeTime( us );
	}

	constexpr float asSeconds() const noexcept
	{
		return static_cast<float>( static_cast<double>( m_microseconds ) / 1000000.0 );
	}

	constexpr int32_t asMilliseconds() const noexcept
	{
		return static_cast<int32_t>( m_microseconds / 1000 );
	}

	constexpr int64_t asMicroseconds() const noexcept
	{
		return m_microseconds;
	}

	static const FeTime Zero;

private:
	constexpr explicit FeTime( int64_t us ) noexcept : m_microseconds( us ) {}

	int64_t m_microseconds;
};

inline constexpr FeTime FeTime::Zero{};

inline constexpr FeTime fe_seconds( float amount ) noexcept
{
	return FeTime::fromMicroseconds( static_cast<int64_t>( static_cast<double>( amount ) * 1000000.0 ) );
}

inline constexpr FeTime fe_milliseconds( int32_t amount ) noexcept
{
	return FeTime::fromMicroseconds( static_cast<int64_t>( amount ) * 1000 );
}

inline constexpr FeTime fe_microseconds( int64_t amount ) noexcept
{
	return FeTime::fromMicroseconds( amount );
}

inline constexpr bool operator==( FeTime left, FeTime right ) noexcept
{
	return left.asMicroseconds() == right.asMicroseconds();
}

inline constexpr bool operator!=( FeTime left, FeTime right ) noexcept
{
	return left.asMicroseconds() != right.asMicroseconds();
}

inline constexpr bool operator<( FeTime left, FeTime right ) noexcept
{
	return left.asMicroseconds() < right.asMicroseconds();
}

inline constexpr bool operator>( FeTime left, FeTime right ) noexcept
{
	return left.asMicroseconds() > right.asMicroseconds();
}

inline constexpr bool operator<=( FeTime left, FeTime right ) noexcept
{
	return left.asMicroseconds() <= right.asMicroseconds();
}

inline constexpr bool operator>=( FeTime left, FeTime right ) noexcept
{
	return left.asMicroseconds() >= right.asMicroseconds();
}

inline constexpr FeTime operator-( FeTime right ) noexcept
{
	return fe_microseconds( -right.asMicroseconds() );
}

inline constexpr FeTime operator+( FeTime left, FeTime right ) noexcept
{
	return fe_microseconds( left.asMicroseconds() + right.asMicroseconds() );
}

inline constexpr FeTime &operator+=( FeTime &left, FeTime right ) noexcept
{
	return left = left + right;
}

inline constexpr FeTime operator-( FeTime left, FeTime right ) noexcept
{
	return fe_microseconds( left.asMicroseconds() - right.asMicroseconds() );
}

inline constexpr FeTime &operator-=( FeTime &left, FeTime right ) noexcept
{
	return left = left - right;
}

template <typename T, typename = std::enable_if_t<std::is_arithmetic_v<T>>>
inline constexpr FeTime operator*( FeTime left, T right ) noexcept
{
	if constexpr ( std::is_floating_point_v<T> )
		return fe_seconds( static_cast<float>( static_cast<double>( left.asSeconds() ) * static_cast<double>( right ) ) );
	else
		return fe_microseconds( left.asMicroseconds() * static_cast<int64_t>( right ) );
}

template <typename T, typename = std::enable_if_t<std::is_arithmetic_v<T>>>
inline constexpr FeTime operator*( T left, FeTime right ) noexcept
{
	return right * left;
}

template <typename T, typename = std::enable_if_t<std::is_arithmetic_v<T>>>
inline constexpr FeTime &operator*=( FeTime &left, T right ) noexcept
{
	return left = left * right;
}

template <typename T, typename = std::enable_if_t<std::is_arithmetic_v<T>>>
inline constexpr FeTime operator/( FeTime left, T right ) noexcept
{
	if constexpr ( std::is_floating_point_v<T> )
		return fe_seconds( static_cast<float>( static_cast<double>( left.asSeconds() ) / static_cast<double>( right ) ) );
	else
		return fe_microseconds( left.asMicroseconds() / static_cast<int64_t>( right ) );
}

template <typename T, typename = std::enable_if_t<std::is_arithmetic_v<T>>>
inline constexpr FeTime &operator/=( FeTime &left, T right ) noexcept
{
	return left = left / right;
}

class FeClock
{
public:
	FeClock() noexcept
		: m_start( std::chrono::steady_clock::now() )
	{
	}

	FeTime getElapsedTime() const noexcept
	{
		const auto now = std::chrono::steady_clock::now();
		const auto us = std::chrono::duration_cast<std::chrono::microseconds>( now - m_start ).count();
		return fe_microseconds( us );
	}

	FeTime restart() noexcept
	{
		const auto now = std::chrono::steady_clock::now();
		const auto us = std::chrono::duration_cast<std::chrono::microseconds>( now - m_start ).count();
		m_start = now;
		return fe_microseconds( us );
	}

private:
	std::chrono::steady_clock::time_point m_start;
};

inline void fe_sleep( FeTime duration )
{
	if ( duration.asMicroseconds() > 0 )
		std::this_thread::sleep_for( std::chrono::microseconds( duration.asMicroseconds() ) );
}

#endif // FE_TIME_HPP
