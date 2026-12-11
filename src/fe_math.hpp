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

#ifndef FE_MATH_HPP
#define FE_MATH_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

template <typename T>
struct FeVector2
{
	T x{};
	T y{};

	constexpr FeVector2() noexcept = default;
	constexpr FeVector2( T X, T Y ) noexcept : x( X ), y( Y ) {}

	template <typename U>
	constexpr explicit FeVector2( const FeVector2<U> &v ) noexcept
		: x( static_cast<T>( v.x ) ), y( static_cast<T>( v.y ) )
	{
	}
};

template <typename T>
inline constexpr FeVector2<T> operator-( const FeVector2<T> &right ) noexcept
{
	return FeVector2<T>( -right.x, -right.y );
}

template <typename T>
inline constexpr FeVector2<T> &operator+=( FeVector2<T> &left, const FeVector2<T> &right ) noexcept
{
	left.x += right.x;
	left.y += right.y;
	return left;
}

template <typename T>
inline constexpr FeVector2<T> &operator-=( FeVector2<T> &left, const FeVector2<T> &right ) noexcept
{
	left.x -= right.x;
	left.y -= right.y;
	return left;
}

template <typename T>
inline constexpr FeVector2<T> operator+( const FeVector2<T> &left, const FeVector2<T> &right ) noexcept
{
	return FeVector2<T>( left.x + right.x, left.y + right.y );
}

template <typename T>
inline constexpr FeVector2<T> operator-( const FeVector2<T> &left, const FeVector2<T> &right ) noexcept
{
	return FeVector2<T>( left.x - right.x, left.y - right.y );
}

template <typename T>
inline constexpr FeVector2<T> operator*( const FeVector2<T> &left, T right ) noexcept
{
	return FeVector2<T>( left.x * right, left.y * right );
}

template <typename T>
inline constexpr FeVector2<T> operator*( T left, const FeVector2<T> &right ) noexcept
{
	return FeVector2<T>( right.x * left, right.y * left );
}

template <typename T>
inline constexpr FeVector2<T> &operator*=( FeVector2<T> &left, T right ) noexcept
{
	left.x *= right;
	left.y *= right;
	return left;
}

template <typename T>
inline constexpr FeVector2<T> operator/( const FeVector2<T> &left, T right ) noexcept
{
	return FeVector2<T>( left.x / right, left.y / right );
}

template <typename T>
inline constexpr FeVector2<T> &operator/=( FeVector2<T> &left, T right ) noexcept
{
	left.x /= right;
	left.y /= right;
	return left;
}

template <typename T>
inline constexpr bool operator==( const FeVector2<T> &left, const FeVector2<T> &right ) noexcept
{
	return ( left.x == right.x ) && ( left.y == right.y );
}

template <typename T>
inline constexpr bool operator!=( const FeVector2<T> &left, const FeVector2<T> &right ) noexcept
{
	return !( left == right );
}

using FeVector2i = FeVector2<int>;
using FeVector2u = FeVector2<unsigned int>;
using FeVector2f = FeVector2<float>;

struct FeVector3f
{
	float x{ 0.f };
	float y{ 0.f };
	float z{ 0.f };

	constexpr FeVector3f() noexcept = default;
	constexpr FeVector3f( float X, float Y, float Z ) noexcept : x( X ), y( Y ), z( Z ) {}
};

struct FeColor
{
	uint8_t r{ 0 };
	uint8_t g{ 0 };
	uint8_t b{ 0 };
	uint8_t a{ 255 };

	constexpr FeColor() noexcept = default;
	constexpr FeColor( uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha = 255 ) noexcept
		: r( red ), g( green ), b( blue ), a( alpha )
	{
	}

	static const FeColor Black;
	static const FeColor White;
	static const FeColor Red;
	static const FeColor Green;
	static const FeColor Blue;
	static const FeColor Yellow;
	static const FeColor Magenta;
	static const FeColor Cyan;
	static const FeColor Transparent;
};

inline constexpr FeColor FeColor::Black{ 0, 0, 0, 255 };
inline constexpr FeColor FeColor::White{ 255, 255, 255, 255 };
inline constexpr FeColor FeColor::Red{ 255, 0, 0, 255 };
inline constexpr FeColor FeColor::Green{ 0, 255, 0, 255 };
inline constexpr FeColor FeColor::Blue{ 0, 0, 255, 255 };
inline constexpr FeColor FeColor::Yellow{ 255, 255, 0, 255 };
inline constexpr FeColor FeColor::Magenta{ 255, 0, 255, 255 };
inline constexpr FeColor FeColor::Cyan{ 0, 255, 255, 255 };
inline constexpr FeColor FeColor::Transparent{ 0, 0, 0, 0 };

inline constexpr bool operator==( const FeColor &left, const FeColor &right ) noexcept
{
	return ( left.r == right.r ) && ( left.g == right.g )
		&& ( left.b == right.b ) && ( left.a == right.a );
}

inline constexpr bool operator!=( const FeColor &left, const FeColor &right ) noexcept
{
	return !( left == right );
}

inline constexpr FeColor operator+( const FeColor &left, const FeColor &right ) noexcept
{
	return FeColor(
		static_cast<uint8_t>( std::min( int( left.r ) + int( right.r ), 255 ) ),
		static_cast<uint8_t>( std::min( int( left.g ) + int( right.g ), 255 ) ),
		static_cast<uint8_t>( std::min( int( left.b ) + int( right.b ), 255 ) ),
		static_cast<uint8_t>( std::min( int( left.a ) + int( right.a ), 255 ) ) );
}

inline constexpr FeColor operator-( const FeColor &left, const FeColor &right ) noexcept
{
	return FeColor(
		static_cast<uint8_t>( std::max( int( left.r ) - int( right.r ), 0 ) ),
		static_cast<uint8_t>( std::max( int( left.g ) - int( right.g ), 0 ) ),
		static_cast<uint8_t>( std::max( int( left.b ) - int( right.b ), 0 ) ),
		static_cast<uint8_t>( std::max( int( left.a ) - int( right.a ), 0 ) ) );
}

inline constexpr FeColor operator*( const FeColor &left, const FeColor &right ) noexcept
{
	return FeColor(
		static_cast<uint8_t>( int( left.r ) * int( right.r ) / 255 ),
		static_cast<uint8_t>( int( left.g ) * int( right.g ) / 255 ),
		static_cast<uint8_t>( int( left.b ) * int( right.b ) / 255 ),
		static_cast<uint8_t>( int( left.a ) * int( right.a ) / 255 ) );
}

template <typename T>
struct FeRect
{
	T left{};
	T top{};
	T width{};
	T height{};

	constexpr FeRect() noexcept = default;
	constexpr FeRect( T rectLeft, T rectTop, T rectWidth, T rectHeight ) noexcept
		: left( rectLeft ), top( rectTop ), width( rectWidth ), height( rectHeight )
	{
	}

	constexpr FeRect( const FeVector2<T> &position, const FeVector2<T> &size ) noexcept
		: left( position.x ), top( position.y ), width( size.x ), height( size.y )
	{
	}

	template <typename U>
	constexpr explicit FeRect( const FeRect<U> &r ) noexcept
		: left( static_cast<T>( r.left ) ),
		top( static_cast<T>( r.top ) ),
		width( static_cast<T>( r.width ) ),
		height( static_cast<T>( r.height ) )
	{
	}

	constexpr bool contains( T x, T y ) const noexcept
	{
		const T minX = std::min( left, static_cast<T>( left + width ) );
		const T maxX = std::max( left, static_cast<T>( left + width ) );
		const T minY = std::min( top, static_cast<T>( top + height ) );
		const T maxY = std::max( top, static_cast<T>( top + height ) );
		return ( x >= minX ) && ( x < maxX ) && ( y >= minY ) && ( y < maxY );
	}

	constexpr bool contains( const FeVector2<T> &point ) const noexcept
	{
		return contains( point.x, point.y );
	}
};

template <typename T>
inline constexpr bool operator==( const FeRect<T> &left, const FeRect<T> &right ) noexcept
{
	return ( left.left == right.left ) && ( left.width == right.width )
		&& ( left.top == right.top ) && ( left.height == right.height );
}

template <typename T>
inline constexpr bool operator!=( const FeRect<T> &left, const FeRect<T> &right ) noexcept
{
	return !( left == right );
}

using FeIntRect = FeRect<int>;
using FeFloatRect = FeRect<float>;

class FeTransform
{
public:
	constexpr FeTransform() noexcept
		: m_matrix{
			1.f, 0.f, 0.f, 0.f,
			0.f, 1.f, 0.f, 0.f,
			0.f, 0.f, 1.f, 0.f,
			0.f, 0.f, 0.f, 1.f }
	{
	}

	constexpr FeTransform(
		float a00, float a01, float a02,
		float a10, float a11, float a12,
		float a20, float a21, float a22 ) noexcept
		: m_matrix{
			a00, a10, 0.f, a20,
			a01, a11, 0.f, a21,
			0.f, 0.f, 1.f, 0.f,
			a02, a12, 0.f, a22 }
	{
	}

	constexpr const float *getMatrix() const noexcept
	{
		return m_matrix;
	}

	constexpr FeTransform getInverse() const noexcept
	{
		const float det = m_matrix[0] * ( m_matrix[15] * m_matrix[5] - m_matrix[7] * m_matrix[13] )
			- m_matrix[1] * ( m_matrix[15] * m_matrix[4] - m_matrix[7] * m_matrix[12] )
			+ m_matrix[3] * ( m_matrix[13] * m_matrix[4] - m_matrix[5] * m_matrix[12] );

		if ( det != 0.f )
		{
			return FeTransform(
				 ( m_matrix[15] * m_matrix[5] - m_matrix[7] * m_matrix[13] ) / det,
				-( m_matrix[15] * m_matrix[4] - m_matrix[7] * m_matrix[12] ) / det,
				 ( m_matrix[13] * m_matrix[4] - m_matrix[5] * m_matrix[12] ) / det,
				-( m_matrix[15] * m_matrix[1] - m_matrix[3] * m_matrix[13] ) / det,
				 ( m_matrix[15] * m_matrix[0] - m_matrix[3] * m_matrix[12] ) / det,
				-( m_matrix[13] * m_matrix[0] - m_matrix[1] * m_matrix[12] ) / det,
				 ( m_matrix[7]  * m_matrix[1] - m_matrix[3] * m_matrix[5]  ) / det,
				-( m_matrix[7]  * m_matrix[0] - m_matrix[3] * m_matrix[4]  ) / det,
				 ( m_matrix[5]  * m_matrix[0] - m_matrix[1] * m_matrix[4]  ) / det );
		}
		return FeTransform();
	}

	constexpr FeVector2f transformPoint( float x, float y ) const noexcept
	{
		return FeVector2f(
			m_matrix[0] * x + m_matrix[4] * y + m_matrix[12],
			m_matrix[1] * x + m_matrix[5] * y + m_matrix[13] );
	}

	constexpr FeVector2f transformPoint( const FeVector2f &point ) const noexcept
	{
		return transformPoint( point.x, point.y );
	}

	constexpr FeFloatRect transformRect( const FeFloatRect &rectangle ) const noexcept
	{
		const FeVector2f points[4] = {
			transformPoint( rectangle.left, rectangle.top ),
			transformPoint( rectangle.left, rectangle.top + rectangle.height ),
			transformPoint( rectangle.left + rectangle.width, rectangle.top ),
			transformPoint( rectangle.left + rectangle.width, rectangle.top + rectangle.height )
		};

		float left = points[0].x;
		float top = points[0].y;
		float right = points[0].x;
		float bottom = points[0].y;

		for ( int i = 1; i < 4; ++i )
		{
			if ( points[i].x < left )
				left = points[i].x;
			else if ( points[i].x > right )
				right = points[i].x;

			if ( points[i].y < top )
				top = points[i].y;
			else if ( points[i].y > bottom )
				bottom = points[i].y;
		}

		return FeFloatRect( left, top, right - left, bottom - top );
	}

	constexpr FeTransform &combine( const FeTransform &transform ) noexcept
	{
		const float *a = m_matrix;
		const float *b = transform.m_matrix;

		*this = FeTransform(
			a[0] * b[0]  + a[4] * b[1]  + a[12] * b[3],
			a[0] * b[4]  + a[4] * b[5]  + a[12] * b[7],
			a[0] * b[12] + a[4] * b[13] + a[12] * b[15],
			a[1] * b[0]  + a[5] * b[1]  + a[13] * b[3],
			a[1] * b[4]  + a[5] * b[5]  + a[13] * b[7],
			a[1] * b[12] + a[5] * b[13] + a[13] * b[15],
			a[3] * b[0]  + a[7] * b[1]  + a[15] * b[3],
			a[3] * b[4]  + a[7] * b[5]  + a[15] * b[7],
			a[3] * b[12] + a[7] * b[13] + a[15] * b[15] );

		return *this;
	}

	constexpr FeTransform &translate( float x, float y ) noexcept
	{
		FeTransform translation(
			1.f, 0.f, x,
			0.f, 1.f, y,
			0.f, 0.f, 1.f );
		return combine( translation );
	}

	constexpr FeTransform &translate( const FeVector2f &offset ) noexcept
	{
		return translate( offset.x, offset.y );
	}

	FeTransform &rotate( float angle ) noexcept
	{
		const float rad = angle * 3.141592654f / 180.f;
		const float c = std::cos( rad );
		const float s = std::sin( rad );

		FeTransform rotation(
			c,  -s,  0.f,
			s,   c,  0.f,
			0.f, 0.f, 1.f );
		return combine( rotation );
	}

	FeTransform &rotate( float angle, float centerX, float centerY ) noexcept
	{
		const float rad = angle * 3.141592654f / 180.f;
		const float c = std::cos( rad );
		const float s = std::sin( rad );

		FeTransform rotation(
			c,  -s,  centerX * ( 1.f - c ) + centerY * s,
			s,   c,  centerY * ( 1.f - c ) - centerX * s,
			0.f, 0.f, 1.f );
		return combine( rotation );
	}

	FeTransform &rotate( float angle, const FeVector2f &center ) noexcept
	{
		return rotate( angle, center.x, center.y );
	}

	constexpr FeTransform &scale( float scaleX, float scaleY ) noexcept
	{
		FeTransform scaling(
			scaleX, 0.f,    0.f,
			0.f,    scaleY, 0.f,
			0.f,    0.f,    1.f );
		return combine( scaling );
	}

	constexpr FeTransform &scale( float scaleX, float scaleY, float centerX, float centerY ) noexcept
	{
		FeTransform scaling(
			scaleX, 0.f,    centerX * ( 1.f - scaleX ),
			0.f,    scaleY, centerY * ( 1.f - scaleY ),
			0.f,    0.f,    1.f );
		return combine( scaling );
	}

	constexpr FeTransform &scale( const FeVector2f &factors ) noexcept
	{
		return scale( factors.x, factors.y );
	}

	constexpr FeTransform &scale( const FeVector2f &factors, const FeVector2f &center ) noexcept
	{
		return scale( factors.x, factors.y, center.x, center.y );
	}

	static const FeTransform Identity;

private:
	float m_matrix[16];
};

inline constexpr FeTransform FeTransform::Identity{};

inline constexpr FeTransform operator*( const FeTransform &left, const FeTransform &right ) noexcept
{
	return FeTransform( left ).combine( right );
}

inline constexpr FeTransform &operator*=( FeTransform &left, const FeTransform &right ) noexcept
{
	return left.combine( right );
}

inline constexpr FeVector2f operator*( const FeTransform &left, const FeVector2f &right ) noexcept
{
	return left.transformPoint( right );
}

inline constexpr bool operator==( const FeTransform &left, const FeTransform &right ) noexcept
{
	const float *a = left.getMatrix();
	const float *b = right.getMatrix();
	return ( a[0] == b[0] ) && ( a[1] == b[1] ) && ( a[3] == b[3] )
		&& ( a[4] == b[4] ) && ( a[5] == b[5] ) && ( a[7] == b[7] )
		&& ( a[12] == b[12] ) && ( a[13] == b[13] ) && ( a[15] == b[15] );
}

inline constexpr bool operator!=( const FeTransform &left, const FeTransform &right ) noexcept
{
	return !( left == right );
}

class FeTransformable
{
public:
	FeTransformable() noexcept = default;
	virtual ~FeTransformable() = default;

	void setPosition( float x, float y ) noexcept
	{
		m_position.x = x;
		m_position.y = y;
		m_transformNeedUpdate = true;
		m_inverseTransformNeedUpdate = true;
	}

	void setPosition( const FeVector2f &position ) noexcept
	{
		setPosition( position.x, position.y );
	}

	void setRotation( float angle ) noexcept
	{
		m_rotation = std::fmod( angle, 360.f );
		if ( m_rotation < 0.f )
			m_rotation += 360.f;
		m_transformNeedUpdate = true;
		m_inverseTransformNeedUpdate = true;
	}

	void setScale( float factorX, float factorY ) noexcept
	{
		m_scale.x = factorX;
		m_scale.y = factorY;
		m_transformNeedUpdate = true;
		m_inverseTransformNeedUpdate = true;
	}

	void setScale( const FeVector2f &factors ) noexcept
	{
		setScale( factors.x, factors.y );
	}

	void setOrigin( float x, float y ) noexcept
	{
		m_origin.x = x;
		m_origin.y = y;
		m_transformNeedUpdate = true;
		m_inverseTransformNeedUpdate = true;
	}

	void setOrigin( const FeVector2f &origin ) noexcept
	{
		setOrigin( origin.x, origin.y );
	}

	const FeVector2f &getPosition() const noexcept { return m_position; }
	float getRotation() const noexcept { return m_rotation; }
	const FeVector2f &getScale() const noexcept { return m_scale; }
	const FeVector2f &getOrigin() const noexcept { return m_origin; }

	void move( float offsetX, float offsetY ) noexcept
	{
		setPosition( m_position.x + offsetX, m_position.y + offsetY );
	}

	void move( const FeVector2f &offset ) noexcept
	{
		setPosition( m_position.x + offset.x, m_position.y + offset.y );
	}

	void rotate( float angle ) noexcept
	{
		setRotation( m_rotation + angle );
	}

	void scale( float factorX, float factorY ) noexcept
	{
		setScale( m_scale.x * factorX, m_scale.y * factorY );
	}

	void scale( const FeVector2f &factor ) noexcept
	{
		setScale( m_scale.x * factor.x, m_scale.y * factor.y );
	}

	const FeTransform &getTransform() const noexcept
	{
		if ( m_transformNeedUpdate )
		{
			const float angle  = -m_rotation * 3.141592654f / 180.f;
			const float cosine = std::cos( angle );
			const float sine   = std::sin( angle );
			const float sxc    = m_scale.x * cosine;
			const float syc    = m_scale.y * cosine;
			const float sxs    = m_scale.x * sine;
			const float sys    = m_scale.y * sine;
			const float tx     = -m_origin.x * sxc - m_origin.y * sys + m_position.x;
			const float ty     =  m_origin.x * sxs - m_origin.y * syc + m_position.y;

			m_transform = FeTransform(
				 sxc, sys, tx,
				-sxs, syc, ty,
				 0.f, 0.f, 1.f );
			m_transformNeedUpdate = false;
		}
		return m_transform;
	}

	const FeTransform &getInverseTransform() const noexcept
	{
		if ( m_inverseTransformNeedUpdate )
		{
			m_inverseTransform = getTransform().getInverse();
			m_inverseTransformNeedUpdate = false;
		}
		return m_inverseTransform;
	}

private:
	FeVector2f m_origin{ 0.f, 0.f };
	FeVector2f m_position{ 0.f, 0.f };
	float m_rotation{ 0.f };
	FeVector2f m_scale{ 1.f, 1.f };
	mutable FeTransform m_transform{};
	mutable bool m_transformNeedUpdate{ true };
	mutable FeTransform m_inverseTransform{};
	mutable bool m_inverseTransformNeedUpdate{ true };
};

#endif // FE_MATH_HPP
