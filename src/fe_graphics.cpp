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

#include "fe_graphics.hpp"
#include "fe_blend.hpp"
#include "fe_gl.hpp"
#include "nowide/cstdio.hpp"
#include <SDL3/SDL.h>
#include <zlib.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <iostream>
#include <sstream>

const FeRenderStates FeRenderStates::Default{};

namespace
{
	struct SavedFboState
	{
		const FeRenderTexture *owner;
		GLint fbo;
		GLint viewport[4];
	};

	std::vector<SavedFboState> g_fboStack;

	GLuint g_whiteTexture = 0;
	FeShaderProgram *g_defaultShader = nullptr;

	GLuint get_white_texture()
	{
		if ( !g_whiteTexture )
		{
			const uint8_t white[4] = { 255, 255, 255, 255 };
			if ( fe_gl::ActiveTexture )
				fe_gl::ActiveTexture( GL_TEXTURE0 );
			glGenTextures( 1, &g_whiteTexture );
			glBindTexture( GL_TEXTURE_2D, g_whiteTexture );
			glPixelStorei( GL_UNPACK_ALIGNMENT, 1 );
			glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST );
			glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST );
			glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
			glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
			glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white );
			glBindTexture( GL_TEXTURE_2D, 0 );
		}
		return g_whiteTexture;
	}

	const char *DEFAULT_VERT_SRC =
		"#version 330 core\n"
		"layout(location = 0) in vec2 fe_aPosition;\n"
		"layout(location = 1) in vec4 fe_aColor;\n"
		"layout(location = 2) in vec2 fe_aTexCoord;\n"
		"uniform mat4 fe_uMVP;\n"
		"uniform mat4 fe_uTexMatrix[1];\n"
		"out vec4 fe_vColor;\n"
		"out vec4 fe_vTexCoord[1];\n"
		"void main()\n"
		"{\n"
		"    fe_vColor = fe_aColor;\n"
		"    fe_vTexCoord[0] = fe_uTexMatrix[0] * vec4(fe_aTexCoord, 0.0, 1.0);\n"
		"    gl_Position = fe_uMVP * vec4(fe_aPosition, 0.0, 1.0);\n"
		"}\n";

	const char *DEFAULT_FRAG_SRC =
		"#version 330 core\n"
		"uniform sampler2D fe_uTexture;\n"
		"in vec4 fe_vColor;\n"
		"in vec4 fe_vTexCoord[1];\n"
		"out vec4 fe_FragColor;\n"
		"void main()\n"
		"{\n"
		"    fe_FragColor = fe_vColor * texture(fe_uTexture, fe_vTexCoord[0].xy);\n"
		"}\n";

	const FeShaderProgram *get_default_shader()
	{
		if ( !g_defaultShader )
		{
			g_defaultShader = new FeShaderProgram();
			if ( !g_defaultShader->loadFromMemory( DEFAULT_VERT_SRC, DEFAULT_FRAG_SRC ) )
			{
				delete g_defaultShader;
				g_defaultShader = nullptr;
			}
		}
		return g_defaultShader;
	}

	void mul_mat4( float out[16], const float a[16], const float b[16] ) noexcept
	{
		float tmp[16];
		for ( int col = 0; col < 4; ++col )
		{
			for ( int row = 0; row < 4; ++row )
			{
				tmp[col * 4 + row] =
					a[0 * 4 + row] * b[col * 4 + 0] +
					a[1 * 4 + row] * b[col * 4 + 1] +
					a[2 * 4 + row] * b[col * 4 + 2] +
					a[3 * 4 + row] * b[col * 4 + 3];
			}
		}
		std::memcpy( out, tmp, sizeof( tmp ) );
	}

	GLenum to_gl_factor( FeBlendMode::Factor f ) noexcept
	{
		switch ( f )
		{
			case FeBlendMode::Zero:             return GL_ZERO;
			case FeBlendMode::One:              return GL_ONE;
			case FeBlendMode::SrcColor:         return GL_SRC_COLOR;
			case FeBlendMode::OneMinusSrcColor: return GL_ONE_MINUS_SRC_COLOR;
			case FeBlendMode::DstColor:         return GL_DST_COLOR;
			case FeBlendMode::OneMinusDstColor: return GL_ONE_MINUS_DST_COLOR;
			case FeBlendMode::SrcAlpha:         return GL_SRC_ALPHA;
			case FeBlendMode::OneMinusSrcAlpha: return GL_ONE_MINUS_SRC_ALPHA;
			case FeBlendMode::DstAlpha:         return GL_DST_ALPHA;
			case FeBlendMode::OneMinusDstAlpha: return GL_ONE_MINUS_DST_ALPHA;
		}
		return GL_ONE;
	}

	GLenum to_gl_equation( FeBlendMode::Equation eq ) noexcept
	{
		switch ( eq )
		{
			case FeBlendMode::Add:             return GL_FUNC_ADD;
			case FeBlendMode::Subtract:        return GL_FUNC_SUBTRACT;
			case FeBlendMode::ReverseSubtract: return GL_FUNC_REVERSE_SUBTRACT;
		}
		return GL_FUNC_ADD;
	}

	GLenum to_gl_primitive( FePrimitiveType t ) noexcept
	{
		switch ( t )
		{
			case FePrimitiveType::Triangles:     return GL_TRIANGLES;
			case FePrimitiveType::TriangleStrip: return GL_TRIANGLE_STRIP;
			case FePrimitiveType::TriangleFan:   return GL_TRIANGLE_FAN;
			case FePrimitiveType::Lines:         return GL_LINES;
			case FePrimitiveType::LineStrip:     return GL_LINE_STRIP;
			case FePrimitiveType::Points:        return GL_POINTS;
		}
		return GL_TRIANGLES;
	}

	bool is_ident_char( char c ) noexcept
	{
		return std::isalnum( static_cast<unsigned char>( c ) ) || c == '_';
	}

	std::string replace_ident( const std::string &src, const std::string &from, const std::string &to )
	{
		std::string out;
		out.reserve( src.size() );
		size_t pos = 0;
		while ( pos < src.size() )
		{
			size_t found = src.find( from, pos );
			if ( found == std::string::npos )
			{
				out.append( src, pos, src.size() - pos );
				break;
			}

			bool left_ok = ( found == 0 ) || !is_ident_char( src[found - 1] );
			size_t after = found + from.size();
			bool right_ok = ( after >= src.size() ) || !is_ident_char( src[after] );

			if ( left_ok && right_ok )
			{
				out.append( src, pos, found - pos );
				out.append( to );
				pos = after;
			}
			else
			{
				out.append( src, pos, found - pos + 1 );
				pos = found + 1;
			}
		}
		return out;
	}

	int extract_glsl_version( const std::string &src )
	{
		size_t pos = src.find( "#version" );
		if ( pos == std::string::npos )
			return 0;
		pos += 8;
		while ( pos < src.size() && ( src[pos] == ' ' || src[pos] == '\t' ) )
			++pos;
		int ver = 0;
		while ( pos < src.size() && std::isdigit( static_cast<unsigned char>( src[pos] ) ) )
		{
			ver = ver * 10 + ( src[pos] - '0' );
			++pos;
		}
		return ver;
	}

	std::string strip_version_directive( const std::string &src )
	{
		size_t pos = src.find( "#version" );
		if ( pos == std::string::npos )
			return src;
		size_t line_end = src.find( '\n', pos );
		std::string out = src.substr( 0, pos );
		if ( line_end != std::string::npos )
			out += src.substr( line_end + 1 );
		return out;
	}

	std::string translate_shader_source( const std::string &raw, bool is_vertex )
	{
		if ( extract_glsl_version( raw ) >= 330 )
			return raw;

		std::string body = strip_version_directive( raw );

		if ( is_vertex )
		{
			body = replace_ident( body, "gl_Vertex", "vec4(fe_aPosition, 0.0, 1.0)" );
			body = replace_ident( body, "gl_Color", "fe_aColor" );
			body = replace_ident( body, "gl_FrontColor", "fe_vColor" );
			body = replace_ident( body, "gl_MultiTexCoord0", "vec4(fe_aTexCoord, 0.0, 1.0)" );
			body = replace_ident( body, "gl_ModelViewProjectionMatrix", "fe_uMVP" );
			body = replace_ident( body, "gl_TextureMatrix", "fe_uTexMatrix" );
			body = replace_ident( body, "gl_TexCoord", "fe_vTexCoord" );
			body = replace_ident( body, "attribute", "in" );
			body = replace_ident( body, "varying", "out" );
			body = replace_ident( body, "texture", "fe_uTexture" );
			body = replace_ident( body, "texture2D", "texture" );

			static const char *VERT_PREAMBLE =
				"#version 330 core\n"
				"layout(location = 0) in vec2 fe_aPosition;\n"
				"layout(location = 1) in vec4 fe_aColor;\n"
				"layout(location = 2) in vec2 fe_aTexCoord;\n"
				"uniform mat4 fe_uMVP;\n"
				"uniform mat4 fe_uTexMatrix[1];\n"
				"out vec4 fe_vColor;\n"
				"out vec4 fe_vTexCoord[1];\n"
				"#define ftransform() (fe_uMVP * vec4(fe_aPosition, 0.0, 1.0))\n";

			return std::string( VERT_PREAMBLE ) + body;
		}
		else
		{
			body = replace_ident( body, "gl_Color", "fe_vColor" );
			body = replace_ident( body, "gl_TexCoord", "fe_vTexCoord" );
			body = replace_ident( body, "gl_FragColor", "fe_FragColor" );
			body = replace_ident( body, "varying", "in" );
			body = replace_ident( body, "texture", "fe_uTexture" );
			body = replace_ident( body, "texture2D", "texture" );

			static const char *FRAG_PREAMBLE =
				"#version 330 core\n"
				"in vec4 fe_vColor;\n"
				"in vec4 fe_vTexCoord[1];\n"
				"out vec4 fe_FragColor;\n";

			return std::string( FRAG_PREAMBLE ) + body;
		}
	}

	GLuint compile_shader( GLenum type, const std::string &source )
	{
		GLuint sh = fe_gl::CreateShader( type );
		if ( !sh )
			return 0;

		const char *cstr = source.c_str();
		GLint len = static_cast<GLint>( source.size() );
		fe_gl::ShaderSource( sh, 1, &cstr, &len );
		fe_gl::CompileShader( sh );

		GLint ok = GL_FALSE;
		fe_gl::GetShaderiv( sh, GL_COMPILE_STATUS, &ok );
		if ( !ok )
		{
			const char *stage = ( type == GL_VERTEX_SHADER ) ? "vertex"
				: ( type == GL_FRAGMENT_SHADER ) ? "fragment"
				: "unknown";

			GLint logLen = 0;
			fe_gl::GetShaderiv( sh, GL_INFO_LOG_LENGTH, &logLen );
			std::string log( static_cast<size_t>( std::max( logLen, 1 ) ), '\0' );
			fe_gl::GetShaderInfoLog( sh, logLen, nullptr, log.data() );

			std::cerr << "OpenGL " << stage << " shader compile error:\n"
				<< log.c_str() << "\n--- " << stage << " shader source ---\n";
			std::istringstream iss( source );
			std::string line;
			int lineNum = 1;
			while ( std::getline( iss, line ) )
			{
				std::cerr << lineNum << ": " << line << '\n';
				++lineNum;
			}
			std::cerr << std::flush;

			fe_gl::DeleteShader( sh );
			return 0;
		}
		return sh;
	}

	void write_be32( uint8_t *dst, uint32_t v ) noexcept
	{
		dst[0] = static_cast<uint8_t>( ( v >> 24 ) & 0xFF );
		dst[1] = static_cast<uint8_t>( ( v >> 16 ) & 0xFF );
		dst[2] = static_cast<uint8_t>( ( v >> 8 ) & 0xFF );
		dst[3] = static_cast<uint8_t>( v & 0xFF );
	}

	bool write_png_chunk( FILE *fp, const char type[4], const uint8_t *data, uint32_t len )
	{
		uint8_t lenBuf[4];
		write_be32( lenBuf, len );
		if ( std::fwrite( lenBuf, 1, 4, fp ) != 4 )
			return false;
		if ( std::fwrite( type, 1, 4, fp ) != 4 )
			return false;
		if ( len > 0 && std::fwrite( data, 1, len, fp ) != len )
			return false;

		uLong crc = crc32( 0L, Z_NULL, 0 );
		crc = crc32( crc, reinterpret_cast<const Bytef *>( type ), 4 );
		if ( len > 0 )
			crc = crc32( crc, reinterpret_cast<const Bytef *>( data ), len );

		uint8_t crcBuf[4];
		write_be32( crcBuf, static_cast<uint32_t>( crc ) );
		return std::fwrite( crcBuf, 1, 4, fp ) == 4;
	}
}

// ============================================================================
// FeTexture
// ============================================================================

FeTexture::FeTexture() = default;

FeTexture::~FeTexture()
{
	destroy();
}

FeTexture::FeTexture( const FeTexture &other )
	: m_smooth( other.m_smooth ),
	  m_repeated( other.m_repeated ),
	  m_hasMipmap( false ),
	  m_pixelsFlipped( other.m_pixelsFlipped )
{
	if ( other.m_texture && other.m_size.x > 0 && other.m_size.y > 0 )
	{
		std::vector<uint8_t> pixels;
		unsigned int w = 0, h = 0;
		if ( other.copyToPixels( pixels, w, h ) )
		{
			loadFromPixels( w, h, pixels.data() );
			m_pixelsFlipped = false; // copyToPixels returns top-down RGBA
			if ( other.m_hasMipmap )
				generateMipmap();
		}
	}
}

FeTexture &FeTexture::operator=( const FeTexture &other )
{
	if ( this != &other )
	{
		FeTexture tmp( other );
		*this = std::move( tmp );
	}
	return *this;
}

FeTexture::FeTexture( FeTexture &&other ) noexcept
	: m_texture( other.m_texture ),
	  m_size( other.m_size ),
	  m_smooth( other.m_smooth ),
	  m_repeated( other.m_repeated ),
	  m_hasMipmap( other.m_hasMipmap ),
	  m_pixelsFlipped( other.m_pixelsFlipped )
{
	other.m_texture = 0;
	other.m_size = { 0, 0 };
	other.m_hasMipmap = false;
	other.m_pixelsFlipped = false;
}

FeTexture &FeTexture::operator=( FeTexture &&other ) noexcept
{
	if ( this != &other )
	{
		destroy();
		m_texture = other.m_texture;
		m_size = other.m_size;
		m_smooth = other.m_smooth;
		m_repeated = other.m_repeated;
		m_hasMipmap = other.m_hasMipmap;
		m_pixelsFlipped = other.m_pixelsFlipped;

		other.m_texture = 0;
		other.m_size = { 0, 0 };
		other.m_hasMipmap = false;
		other.m_pixelsFlipped = false;
	}
	return *this;
}

void FeTexture::destroy()
{
	if ( m_texture )
	{
		if ( SDL_GL_GetCurrentContext() )
			glDeleteTextures( 1, &m_texture );
		m_texture = 0;
	}
	m_size = { 0, 0 };
	m_hasMipmap = false;
	m_pixelsFlipped = false;
}

bool FeTexture::create( unsigned int width, unsigned int height )
{
	if ( width == 0 || height == 0 )
		return false;

	if ( !fe_gl::is_initialized() )
		fe_gl::init();

	if ( !m_texture )
		glGenTextures( 1, &m_texture );

	m_size = { width, height };
	m_hasMipmap = false;
	m_pixelsFlipped = false;

	if ( fe_gl::ActiveTexture )
		fe_gl::ActiveTexture( GL_TEXTURE0 );
	glBindTexture( GL_TEXTURE_2D, m_texture );
	glPixelStorei( GL_UNPACK_ALIGNMENT, 1 );
	glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA8,
		static_cast<GLsizei>( width ), static_cast<GLsizei>( height ),
		0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr );
	applyParameters();
	glBindTexture( GL_TEXTURE_2D, 0 );

	return true;
}

bool FeTexture::loadFromPixels( unsigned int width, unsigned int height, const uint8_t *rgba )
{
	if ( !create( width, height ) )
		return false;

	if ( rgba )
		update( rgba );

	return true;
}

void FeTexture::update( const uint8_t *rgba )
{
	update( rgba, m_size.x, m_size.y, 0, 0 );
}

void FeTexture::update( const uint8_t *rgba, unsigned int width, unsigned int height, unsigned int x, unsigned int y )
{
	if ( !m_texture || !rgba || width == 0 || height == 0 )
		return;

	if ( fe_gl::ActiveTexture )
		fe_gl::ActiveTexture( GL_TEXTURE0 );
	glBindTexture( GL_TEXTURE_2D, m_texture );
	glPixelStorei( GL_UNPACK_ALIGNMENT, 1 );
	glTexSubImage2D( GL_TEXTURE_2D, 0,
		static_cast<GLint>( x ), static_cast<GLint>( y ),
		static_cast<GLsizei>( width ), static_cast<GLsizei>( height ),
		GL_RGBA, GL_UNSIGNED_BYTE, rgba );

	if ( m_hasMipmap && fe_gl::GenerateMipmap )
		fe_gl::GenerateMipmap( GL_TEXTURE_2D );

	glBindTexture( GL_TEXTURE_2D, 0 );
	while ( glGetError() != GL_NO_ERROR ) {}
}

void FeTexture::applyParameters()
{
	if ( !m_texture )
		return;

	GLint minFilter;
	if ( m_hasMipmap )
		minFilter = m_smooth ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_LINEAR;
	else
		minFilter = m_smooth ? GL_LINEAR : GL_NEAREST;

	GLint magFilter = m_smooth ? GL_LINEAR : GL_NEAREST;
	GLint wrap = m_repeated ? GL_REPEAT : GL_CLAMP_TO_EDGE;

	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minFilter );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, magFilter );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap );
}

void FeTexture::setSmooth( bool smooth )
{
	if ( m_smooth != smooth )
	{
		m_smooth = smooth;
		if ( m_texture )
		{
			if ( fe_gl::ActiveTexture )
				fe_gl::ActiveTexture( GL_TEXTURE0 );
			glBindTexture( GL_TEXTURE_2D, m_texture );
			applyParameters();
			glBindTexture( GL_TEXTURE_2D, 0 );
		}
	}
}

void FeTexture::setRepeated( bool repeated )
{
	if ( m_repeated != repeated )
	{
		m_repeated = repeated;
		if ( m_texture )
		{
			if ( fe_gl::ActiveTexture )
				fe_gl::ActiveTexture( GL_TEXTURE0 );
			glBindTexture( GL_TEXTURE_2D, m_texture );
			applyParameters();
			glBindTexture( GL_TEXTURE_2D, 0 );
		}
	}
}

bool FeTexture::generateMipmap()
{
	if ( !m_texture || !fe_gl::GenerateMipmap )
		return false;

	m_hasMipmap = true;
	if ( fe_gl::ActiveTexture )
		fe_gl::ActiveTexture( GL_TEXTURE0 );
	glBindTexture( GL_TEXTURE_2D, m_texture );
	fe_gl::GenerateMipmap( GL_TEXTURE_2D );
	applyParameters();
	glBindTexture( GL_TEXTURE_2D, 0 );
	return true;
}

void FeTexture::getTextureMatrix( float out[16] ) const noexcept
{
	std::memset( out, 0, sizeof( float ) * 16 );
	if ( m_size.x == 0 || m_size.y == 0 )
	{
		out[0] = 1.f;
		out[5] = 1.f;
		out[10] = 1.f;
		out[15] = 1.f;
		return;
	}

	const float sx = 1.f / static_cast<float>( m_size.x );
	const float sy = 1.f / static_cast<float>( m_size.y );

	out[0] = sx;
	out[5] = m_pixelsFlipped ? -sy : sy;
	out[10] = 1.f;
	out[13] = m_pixelsFlipped ? 1.f : 0.f;
	out[15] = 1.f;
}

bool FeTexture::copyToPixels( std::vector<uint8_t> &rgbaOut, unsigned int &width, unsigned int &height ) const
{
	if ( !m_texture || m_size.x == 0 || m_size.y == 0 || !fe_gl::has_fbo() )
		return false;

	width = m_size.x;
	height = m_size.y;
	rgbaOut.resize( static_cast<size_t>( width ) * static_cast<size_t>( height ) * 4 );

	GLint prevFbo = 0;
	glGetIntegerv( GL_FRAMEBUFFER_BINDING, &prevFbo );

	GLuint tmpFbo = 0;
	fe_gl::GenFramebuffers( 1, &tmpFbo );
	fe_gl::BindFramebuffer( GL_FRAMEBUFFER, tmpFbo );
	fe_gl::FramebufferTexture2D( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_texture, 0 );

	bool ok = ( fe_gl::CheckFramebufferStatus( GL_FRAMEBUFFER ) == GL_FRAMEBUFFER_COMPLETE );
	if ( ok )
	{
		glPixelStorei( GL_PACK_ALIGNMENT, 1 );
		glReadPixels( 0, 0,
			static_cast<GLsizei>( width ), static_cast<GLsizei>( height ),
			GL_RGBA, GL_UNSIGNED_BYTE, rgbaOut.data() );
	}

	fe_gl::BindFramebuffer( GL_FRAMEBUFFER, static_cast<GLuint>( prevFbo ) );
	fe_gl::DeleteFramebuffers( 1, &tmpFbo );

	if ( ok && m_pixelsFlipped )
	{
		const size_t rowBytes = static_cast<size_t>( width ) * 4;
		std::vector<uint8_t> rowBuf( rowBytes );
		for ( unsigned int y = 0; y < height / 2; ++y )
		{
			uint8_t *top = rgbaOut.data() + static_cast<size_t>( y ) * rowBytes;
			uint8_t *bot = rgbaOut.data() + static_cast<size_t>( height - 1 - y ) * rowBytes;
			std::memcpy( rowBuf.data(), top, rowBytes );
			std::memcpy( top, bot, rowBytes );
			std::memcpy( bot, rowBuf.data(), rowBytes );
		}
	}

	return ok;
}

bool FeTexture::savePixelsToPng( const std::string &filename,
                                 const uint8_t *rgba,
                                 unsigned int width,
                                 unsigned int height )
{
	if ( !rgba || width == 0 || height == 0 )
		return false;

	const size_t rowBytes = static_cast<size_t>( width ) * 4;
	const size_t rawSize = ( 1 + rowBytes ) * static_cast<size_t>( height );
	std::vector<uint8_t> raw( rawSize );

	for ( unsigned int y = 0; y < height; ++y )
	{
		uint8_t *dst = raw.data() + static_cast<size_t>( y ) * ( 1 + rowBytes );
		dst[0] = 0; // PNG filter type 0 (None)
		std::memcpy( dst + 1, rgba + static_cast<size_t>( y ) * rowBytes, rowBytes );
	}

	uLongf compSize = compressBound( static_cast<uLong>( rawSize ) );
	std::vector<uint8_t> comp( compSize );
	if ( compress2( comp.data(), &compSize, raw.data(), static_cast<uLong>( rawSize ), Z_DEFAULT_COMPRESSION ) != Z_OK )
		return false;

	FILE *fp = nowide::fopen( filename.c_str(), "wb" );
	if ( !fp )
		return false;

	static const uint8_t PNG_SIG[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
	bool ok = ( std::fwrite( PNG_SIG, 1, 8, fp ) == 8 );

	if ( ok )
	{
		uint8_t ihdr[13];
		write_be32( ihdr + 0, width );
		write_be32( ihdr + 4, height );
		ihdr[8] = 8;  // bit depth
		ihdr[9] = 6;  // color type: RGBA
		ihdr[10] = 0; // compression
		ihdr[11] = 0; // filter
		ihdr[12] = 0; // interlace
		ok = write_png_chunk( fp, "IHDR", ihdr, 13 );
	}

	if ( ok )
		ok = write_png_chunk( fp, "IDAT", comp.data(), static_cast<uint32_t>( compSize ) );

	if ( ok )
		ok = write_png_chunk( fp, "IEND", nullptr, 0 );

	std::fclose( fp );
	return ok;
}

// ============================================================================
// FeShaderProgram
// ============================================================================

FeShaderProgram::FeShaderProgram() = default;

FeShaderProgram::~FeShaderProgram()
{
	destroy();
}

void FeShaderProgram::destroy()
{
	if ( m_program )
	{
		if ( fe_gl::DeleteProgram && SDL_GL_GetCurrentContext() )
			fe_gl::DeleteProgram( m_program );
		m_program = 0;
	}
	m_mvpLoc = -1;
	m_texMatrixLoc = -1;
	m_currentTextureUniform.clear();
	m_textureBindings.clear();
}

bool FeShaderProgram::isAvailable()
{
	if ( !fe_gl::is_initialized() )
		fe_gl::init();
	return fe_gl::has_shaders();
}

bool FeShaderProgram::loadFromFile( const std::string &filename, Type type )
{
	FeFileInputStream stream( filename );
	return loadFromStream( stream, type );
}

bool FeShaderProgram::loadFromFile( const std::string &vertexFilename, const std::string &fragmentFilename )
{
	FeFileInputStream vstream( vertexFilename );
	FeFileInputStream fstream( fragmentFilename );
	return loadFromStream( vstream, fstream );
}

bool FeShaderProgram::loadFromStream( FeInputStream &stream, Type type )
{
	int64_t sz = stream.getSize();
	if ( sz <= 0 )
		return false;

	std::string src( static_cast<size_t>( sz ), '\0' );
	stream.seek( 0 );
	int64_t rd = stream.read( src.data(), sz );
	if ( rd <= 0 )
		return false;
	src.resize( static_cast<size_t>( rd ) );

	return loadFromMemory( src, type );
}

bool FeShaderProgram::loadFromStream( FeInputStream &vertexStream, FeInputStream &fragmentStream )
{
	int64_t vsz = vertexStream.getSize();
	int64_t fsz = fragmentStream.getSize();
	if ( vsz <= 0 || fsz <= 0 )
		return false;

	std::string vsrc( static_cast<size_t>( vsz ), '\0' );
	vertexStream.seek( 0 );
	int64_t vrd = vertexStream.read( vsrc.data(), vsz );
	if ( vrd <= 0 )
		return false;
	vsrc.resize( static_cast<size_t>( vrd ) );

	std::string fsrc( static_cast<size_t>( fsz ), '\0' );
	fragmentStream.seek( 0 );
	int64_t frd = fragmentStream.read( fsrc.data(), fsz );
	if ( frd <= 0 )
		return false;
	fsrc.resize( static_cast<size_t>( frd ) );

	return loadFromMemory( vsrc, fsrc );
}

bool FeShaderProgram::loadFromMemory( const std::string &shader, Type type )
{
	if ( type == Vertex )
		return compileAndLink( &shader, nullptr );
	else
		return compileAndLink( nullptr, &shader );
}

bool FeShaderProgram::loadFromMemory( const std::string &vertexShader, const std::string &fragmentShader )
{
	return compileAndLink( &vertexShader, &fragmentShader );
}

bool FeShaderProgram::compileAndLink( const std::string *vertSrc, const std::string *fragSrc )
{
	if ( !isAvailable() )
		return false;

	destroy();

	std::string vsCode = vertSrc ? translate_shader_source( *vertSrc, true ) : std::string( DEFAULT_VERT_SRC );
	std::string fsCode = fragSrc ? translate_shader_source( *fragSrc, false ) : std::string( DEFAULT_FRAG_SRC );

	GLuint vs = compile_shader( GL_VERTEX_SHADER, vsCode );
	if ( !vs )
		return false;

	GLuint fs = compile_shader( GL_FRAGMENT_SHADER, fsCode );
	if ( !fs )
	{
		fe_gl::DeleteShader( vs );
		return false;
	}

	GLuint prog = fe_gl::CreateProgram();
	fe_gl::AttachShader( prog, vs );
	fe_gl::AttachShader( prog, fs );

	fe_gl::BindAttribLocation( prog, 0, "fe_aPosition" );
	fe_gl::BindAttribLocation( prog, 1, "fe_aColor" );
	fe_gl::BindAttribLocation( prog, 2, "fe_aTexCoord" );

	fe_gl::LinkProgram( prog );

	fe_gl::DeleteShader( vs );
	fe_gl::DeleteShader( fs );

	GLint linked = GL_FALSE;
	fe_gl::GetProgramiv( prog, GL_LINK_STATUS, &linked );
	if ( !linked )
	{
		GLint logLen = 0;
		fe_gl::GetProgramiv( prog, GL_INFO_LOG_LENGTH, &logLen );
		std::string log( static_cast<size_t>( std::max( logLen, 1 ) ), '\0' );
		fe_gl::GetProgramInfoLog( prog, logLen, nullptr, log.data() );
		std::cerr << "OpenGL shader link error:\n" << log << std::endl;
		fe_gl::DeleteProgram( prog );
		return false;
	}

	m_program = prog;
	m_mvpLoc = fe_gl::GetUniformLocation( m_program, "fe_uMVP" );
	m_texMatrixLoc = fe_gl::GetUniformLocation( m_program, "fe_uTexMatrix[0]" );
	return true;
}

void FeShaderProgram::setUniform( const char *name, float x )
{
	if ( !m_program || !name )
		return;
	GLint prevProg = 0;
	glGetIntegerv( GL_CURRENT_PROGRAM, &prevProg );
	fe_gl::UseProgram( m_program );
	GLint loc = fe_gl::GetUniformLocation( m_program, name );
	if ( loc >= 0 )
		fe_gl::Uniform1f( loc, x );
	fe_gl::UseProgram( static_cast<GLuint>( prevProg ) );
}

void FeShaderProgram::setUniform( const char *name, float x, float y )
{
	if ( !m_program || !name )
		return;
	GLint prevProg = 0;
	glGetIntegerv( GL_CURRENT_PROGRAM, &prevProg );
	fe_gl::UseProgram( m_program );
	GLint loc = fe_gl::GetUniformLocation( m_program, name );
	if ( loc >= 0 )
		fe_gl::Uniform2f( loc, x, y );
	fe_gl::UseProgram( static_cast<GLuint>( prevProg ) );
}

void FeShaderProgram::setUniform( const char *name, float x, float y, float z )
{
	if ( !m_program || !name )
		return;
	GLint prevProg = 0;
	glGetIntegerv( GL_CURRENT_PROGRAM, &prevProg );
	fe_gl::UseProgram( m_program );
	GLint loc = fe_gl::GetUniformLocation( m_program, name );
	if ( loc >= 0 )
		fe_gl::Uniform3f( loc, x, y, z );
	fe_gl::UseProgram( static_cast<GLuint>( prevProg ) );
}

void FeShaderProgram::setUniform( const char *name, float x, float y, float z, float w )
{
	if ( !m_program || !name )
		return;
	GLint prevProg = 0;
	glGetIntegerv( GL_CURRENT_PROGRAM, &prevProg );
	fe_gl::UseProgram( m_program );
	GLint loc = fe_gl::GetUniformLocation( m_program, name );
	if ( loc >= 0 )
		fe_gl::Uniform4f( loc, x, y, z, w );
	fe_gl::UseProgram( static_cast<GLuint>( prevProg ) );
}

void FeShaderProgram::setUniform( const char *name, const FeVector2f &v )
{
	setUniform( name, v.x, v.y );
}

void FeShaderProgram::setUniform( const char *name, const FeVector3f &v )
{
	setUniform( name, v.x, v.y, v.z );
}

void FeShaderProgram::setUniform( const char *name, const FeTexture &texture )
{
	if ( !name )
		return;
	for ( auto &entry : m_textureBindings )
	{
		if ( entry.first == name )
		{
			entry.second = &texture;
			return;
		}
	}
	m_textureBindings.emplace_back( name, &texture );
}

void FeShaderProgram::setUniform( const char *name, CurrentTextureType )
{
	if ( name )
		m_currentTextureUniform = name;
}

void FeShaderProgram::bind( const float mvp[16], const float texMatrix[16], const FeTexture *currentTex ) const
{
	if ( !m_program )
		return;

	fe_gl::UseProgram( m_program );

	if ( m_mvpLoc >= 0 )
		fe_gl::UniformMatrix4fv( m_mvpLoc, 1, GL_FALSE, mvp );
	if ( m_texMatrixLoc >= 0 )
		fe_gl::UniformMatrix4fv( m_texMatrixLoc, 1, GL_FALSE, texMatrix );

	// Unit 0: CurrentTexture
	fe_gl::ActiveTexture( GL_TEXTURE0 );
	GLuint tex0 = ( currentTex && currentTex->getNativeHandle() )
		? currentTex->getNativeHandle()
		: get_white_texture();
	glBindTexture( GL_TEXTURE_2D, tex0 );

	if ( !m_currentTextureUniform.empty() )
	{
		GLint loc = fe_gl::GetUniformLocation( m_program, m_currentTextureUniform.c_str() );
		if ( loc < 0 && m_currentTextureUniform == "texture" )
			loc = fe_gl::GetUniformLocation( m_program, "fe_uTexture" );
		if ( loc >= 0 )
			fe_gl::Uniform1i( loc, 0 );
	}
	else
	{
		GLint loc = fe_gl::GetUniformLocation( m_program, "fe_uTexture" );
		if ( loc < 0 )
			loc = fe_gl::GetUniformLocation( m_program, "texture" );
		if ( loc >= 0 )
			fe_gl::Uniform1i( loc, 0 );
	}

	// Units 1..N: secondary textures
	int unit = 1;
	for ( const auto &binding : m_textureBindings )
	{
		GLint loc = fe_gl::GetUniformLocation( m_program, binding.first.c_str() );
		if ( loc < 0 && binding.first == "texture" )
			loc = fe_gl::GetUniformLocation( m_program, "fe_uTexture" );
		if ( loc >= 0 )
		{
			GLuint texId = binding.second ? binding.second->getNativeHandle() : 0;
			fe_gl::ActiveTexture( GL_TEXTURE0 + static_cast<GLenum>( unit ) );
			glBindTexture( GL_TEXTURE_2D, texId );
			fe_gl::Uniform1i( loc, unit );
			fe_gl::ActiveTexture( GL_TEXTURE0 );
			++unit;
		}
	}

	fe_gl::ActiveTexture( GL_TEXTURE0 );
}

void FeShaderProgram::unbind() const
{
	if ( !m_textureBindings.empty() && fe_gl::ActiveTexture )
	{
		for ( size_t i = 0; i < m_textureBindings.size(); ++i )
		{
			fe_gl::ActiveTexture( GL_TEXTURE1 + static_cast<GLenum>( i ) );
			glBindTexture( GL_TEXTURE_2D, 0 );
		}
		fe_gl::ActiveTexture( GL_TEXTURE0 );
	}
	if ( fe_gl::UseProgram )
		fe_gl::UseProgram( 0 );
}

// ============================================================================
// FeRenderTarget
// ============================================================================

FeRenderTarget::FeRenderTarget()
{
	std::memset( m_projMatrix, 0, sizeof( m_projMatrix ) );
	m_projMatrix[0] = 1.f;
	m_projMatrix[5] = 1.f;
	m_projMatrix[10] = 1.f;
	m_projMatrix[15] = 1.f;
}

FeRenderTarget::~FeRenderTarget()
{
	destroyResources();
}

void FeRenderTarget::ensureResources()
{
	if ( !fe_gl::is_initialized() )
		fe_gl::init();

	if ( !m_vao && fe_gl::GenVertexArrays )
		fe_gl::GenVertexArrays( 1, &m_vao );
	if ( !m_vbo && fe_gl::GenBuffers )
		fe_gl::GenBuffers( 1, &m_vbo );
}

void FeRenderTarget::destroyResources()
{
	const bool hasContext = ( SDL_GL_GetCurrentContext() != NULL );
	if ( m_vbo )
	{
		if ( hasContext && fe_gl::DeleteBuffers )
			fe_gl::DeleteBuffers( 1, &m_vbo );
		m_vbo = 0;
	}
	if ( m_vao )
	{
		if ( hasContext && fe_gl::DeleteVertexArrays )
			fe_gl::DeleteVertexArrays( 1, &m_vao );
		m_vao = 0;
	}
}

void FeRenderTarget::setOrtho( float left, float right, float bottom, float top )
{
	std::memset( m_projMatrix, 0, sizeof( m_projMatrix ) );
	const float rl = right - left;
	const float tb = top - bottom;
	if ( rl != 0.f && tb != 0.f )
	{
		m_projMatrix[0]  = 2.f / rl;
		m_projMatrix[5]  = 2.f / tb;
		m_projMatrix[10] = -1.f;
		m_projMatrix[12] = -( right + left ) / rl;
		m_projMatrix[13] = -( top + bottom ) / tb;
		m_projMatrix[15] = 1.f;
	}
	else
	{
		m_projMatrix[0] = 1.f;
		m_projMatrix[5] = 1.f;
		m_projMatrix[10] = 1.f;
		m_projMatrix[15] = 1.f;
	}
}

void FeRenderTarget::setSize( const FeVector2u &size )
{
	m_size = size;
	setOrtho( 0.f, static_cast<float>( size.x ), static_cast<float>( size.y ), 0.f );
}

void FeRenderTarget::resetGLState( int width, int height )
{
	g_fboStack.clear();

	if ( g_defaultShader )
	{
		delete g_defaultShader;
		g_defaultShader = nullptr;
	}
	if ( g_whiteTexture )
	{
		if ( SDL_GL_GetCurrentContext() )
			glDeleteTextures( 1, &g_whiteTexture );
		g_whiteTexture = 0;
	}
	FeBlend::clear_default_shaders();

	if ( fe_gl::BindFramebuffer )
		fe_gl::BindFramebuffer( GL_FRAMEBUFFER, 0 );

	if ( width > 0 && height > 0 )
		glViewport( 0, 0, static_cast<GLsizei>( width ), static_cast<GLsizei>( height ) );

	glColorMask( GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE );
	glDisable( GL_SCISSOR_TEST );
	glDisable( GL_DEPTH_TEST );
	glDisable( GL_CULL_FACE );

	glEnable( GL_BLEND );
	if ( fe_gl::BlendFuncSeparate )
		fe_gl::BlendFuncSeparate( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA );
	if ( fe_gl::BlendEquationSeparate )
		fe_gl::BlendEquationSeparate( GL_FUNC_ADD, GL_FUNC_ADD );

	if ( fe_gl::BindVertexArray )
		fe_gl::BindVertexArray( 0 );
	if ( fe_gl::BindBuffer )
		fe_gl::BindBuffer( GL_ARRAY_BUFFER, 0 );
	if ( fe_gl::UseProgram )
		fe_gl::UseProgram( 0 );

	if ( fe_gl::ActiveTexture )
	{
		for ( int unit = 3; unit >= 1; --unit )
		{
			fe_gl::ActiveTexture( GL_TEXTURE0 + static_cast<GLenum>( unit ) );
			glBindTexture( GL_TEXTURE_2D, 0 );
		}
		fe_gl::ActiveTexture( GL_TEXTURE0 );
	}
	glBindTexture( GL_TEXTURE_2D, 0 );
	while ( glGetError() != GL_NO_ERROR ) {}
}

void FeRenderTarget::resetGLBindings()
{
	g_fboStack.clear();

	if ( !fe_gl::is_initialized() || !SDL_GL_GetCurrentContext() )
		return;

	if ( fe_gl::BindFramebuffer )
		fe_gl::BindFramebuffer( GL_FRAMEBUFFER, 0 );
	if ( fe_gl::UseProgram )
		fe_gl::UseProgram( 0 );
	if ( fe_gl::ActiveTexture )
	{
		for ( int unit = 3; unit >= 0; --unit )
		{
			fe_gl::ActiveTexture( GL_TEXTURE0 + static_cast<GLenum>( unit ) );
			glBindTexture( GL_TEXTURE_2D, 0 );
		}
	}
	else
	{
		glBindTexture( GL_TEXTURE_2D, 0 );
	}
	while ( glGetError() != GL_NO_ERROR ) {}
}

bool FeRenderTarget::setActive( bool active )
{
	(void)active;
	return true;
}

void FeRenderTarget::clear( const FeColor &color )
{
	if ( !setActive( true ) )
		return;
	glClearColor(
		static_cast<float>( color.r ) / 255.f,
		static_cast<float>( color.g ) / 255.f,
		static_cast<float>( color.b ) / 255.f,
		static_cast<float>( color.a ) / 255.f );
	glClear( GL_COLOR_BUFFER_BIT );
}

void FeRenderTarget::draw( const FeDrawable &drawable, const FeRenderStates &states )
{
	drawable.draw( *this, states );
}

void FeRenderTarget::draw( const FeVertex *vertices,
                           size_t vertexCount,
                           FePrimitiveType type,
                           const FeRenderStates &states )
{
	if ( !vertices || vertexCount == 0 )
		return;

	while ( glGetError() != GL_NO_ERROR ) {}

	if ( !setActive( true ) )
		return;
	ensureResources();

	if ( !m_vao || !m_vbo )
		return;

	// Compute MVP = m_projMatrix * states.transform
	float mvp[16];
	mul_mat4( mvp, m_projMatrix, states.transform.getMatrix() );

	// Compute texture matrix
	float texMatrix[16];
	if ( states.texture )
	{
		states.texture->getTextureMatrix( texMatrix );
	}
	else
	{
		std::memset( texMatrix, 0, sizeof( texMatrix ) );
		texMatrix[0] = 1.f;
		texMatrix[5] = 1.f;
		texMatrix[10] = 1.f;
		texMatrix[15] = 1.f;
	}

	// Apply blend mode
	glEnable( GL_BLEND );
	fe_gl::BlendFuncSeparate(
		to_gl_factor( states.blendMode.colorSrcFactor ),
		to_gl_factor( states.blendMode.colorDstFactor ),
		to_gl_factor( states.blendMode.alphaSrcFactor ),
		to_gl_factor( states.blendMode.alphaDstFactor ) );
	fe_gl::BlendEquationSeparate(
		to_gl_equation( states.blendMode.colorEquation ),
		to_gl_equation( states.blendMode.alphaEquation ) );

	// Bind shader & textures
	const FeShaderProgram *shader = ( states.shader && states.shader->isLoaded() )
		? states.shader
		: get_default_shader();
	if ( !shader || !shader->isLoaded() )
		return;
	shader->bind( mvp, texMatrix, states.texture );

	// Stream vertices into VBO (reallocate with glBufferData to orphan previous storage and avoid capacity desync)
	fe_gl::BindVertexArray( m_vao );
	fe_gl::BindBuffer( GL_ARRAY_BUFFER, m_vbo );

	const size_t neededBytes = vertexCount * sizeof( FeVertex );
	fe_gl::BufferData( GL_ARRAY_BUFFER, static_cast<GLsizeiptr>( neededBytes ), vertices, GL_STREAM_DRAW );

	fe_gl::EnableVertexAttribArray( 0 );
	fe_gl::VertexAttribPointer( 0, 2, GL_FLOAT, GL_FALSE, sizeof( FeVertex ),
		reinterpret_cast<const void *>( offsetof( FeVertex, position ) ) );

	fe_gl::EnableVertexAttribArray( 1 );
	fe_gl::VertexAttribPointer( 1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof( FeVertex ),
		reinterpret_cast<const void *>( offsetof( FeVertex, color ) ) );

	fe_gl::EnableVertexAttribArray( 2 );
	fe_gl::VertexAttribPointer( 2, 2, GL_FLOAT, GL_FALSE, sizeof( FeVertex ),
		reinterpret_cast<const void *>( offsetof( FeVertex, texCoords ) ) );

	glDrawArrays( to_gl_primitive( type ), 0, static_cast<GLsizei>( vertexCount ) );

	fe_gl::BindVertexArray( 0 );
	fe_gl::BindBuffer( GL_ARRAY_BUFFER, 0 );

	shader->unbind();
	if ( fe_gl::ActiveTexture )
		fe_gl::ActiveTexture( GL_TEXTURE0 );
}

// ============================================================================
// FeRenderTexture
// ============================================================================

FeRenderTexture::FeRenderTexture() = default;

FeRenderTexture::~FeRenderTexture()
{
	if ( m_active )
		setActive( false );
	destroy();
}

void FeRenderTexture::destroy()
{
	if ( m_active )
	{
		setActive( false );
		m_active = false;
	}

	if ( m_fbo )
	{
		if ( fe_gl::DeleteFramebuffers && SDL_GL_GetCurrentContext() )
			fe_gl::DeleteFramebuffers( 1, &m_fbo );
		m_fbo = 0;
	}
	m_texture.destroy();
	m_size = { 0, 0 };
}

bool FeRenderTexture::create( unsigned int width, unsigned int height )
{
	if ( !fe_gl::is_initialized() )
		fe_gl::init();

	if ( !fe_gl::has_fbo() )
		return false;

	destroy();

	if ( !m_texture.create( width, height ) )
		return false;

	if ( fe_gl::ActiveTexture )
		fe_gl::ActiveTexture( GL_TEXTURE0 );
	glPixelStorei( GL_UNPACK_ALIGNMENT, 1 );

	m_texture.setFlipped( true );

	GLint prevFbo = 0;
	glGetIntegerv( GL_FRAMEBUFFER_BINDING, &prevFbo );

	fe_gl::GenFramebuffers( 1, &m_fbo );
	fe_gl::BindFramebuffer( GL_FRAMEBUFFER, m_fbo );
	fe_gl::FramebufferTexture2D( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
		m_texture.getNativeHandle(), 0 );

	bool ok = ( fe_gl::CheckFramebufferStatus( GL_FRAMEBUFFER ) == GL_FRAMEBUFFER_COMPLETE );
	if ( ok )
	{
		// Initialize offscreen FBO storage to transparent black so surfaces with
		// surface.clear = false never start with uninitialized VRAM contents.
		GLfloat prevClearColor[4] = { 0.f, 0.f, 0.f, 0.f };
		GLboolean prevColorMask[4] = { GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE };
		GLboolean prevScissor = glIsEnabled( GL_SCISSOR_TEST );
		GLint prevViewport[4] = { 0, 0, 0, 0 };
		glGetFloatv( GL_COLOR_CLEAR_VALUE, prevClearColor );
		glGetBooleanv( GL_COLOR_WRITEMASK, prevColorMask );
		glGetIntegerv( GL_VIEWPORT, prevViewport );

		if ( prevScissor )
			glDisable( GL_SCISSOR_TEST );
		glColorMask( GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE );
		glViewport( 0, 0, static_cast<GLsizei>( width ), static_cast<GLsizei>( height ) );
		glClearColor( 0.f, 0.f, 0.f, 0.f );
		glClear( GL_COLOR_BUFFER_BIT );

		glViewport( prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3] );
		glColorMask( prevColorMask[0], prevColorMask[1], prevColorMask[2], prevColorMask[3] );
		glClearColor( prevClearColor[0], prevClearColor[1], prevClearColor[2], prevClearColor[3] );
		if ( prevScissor )
			glEnable( GL_SCISSOR_TEST );
	}
	fe_gl::BindFramebuffer( GL_FRAMEBUFFER, static_cast<GLuint>( prevFbo ) );

	if ( !ok )
	{
		destroy();
		return false;
	}

	setSize( { width, height } );
	return true;
}

bool FeRenderTexture::setActive( bool active )
{
	if ( !m_fbo || !SDL_GL_GetCurrentContext() )
	{
		if ( !active )
			m_active = false;
		return false;
	}

	if ( active )
	{
		if ( !m_active )
		{
			SavedFboState saved{};
			saved.owner = this;
			glGetIntegerv( GL_FRAMEBUFFER_BINDING, &saved.fbo );
			glGetIntegerv( GL_VIEWPORT, saved.viewport );
			g_fboStack.push_back( saved );

			fe_gl::BindFramebuffer( GL_FRAMEBUFFER, m_fbo );
			glViewport( 0, 0, static_cast<GLsizei>( m_size.x ), static_cast<GLsizei>( m_size.y ) );
			m_active = true;
		}
		else
		{
			fe_gl::BindFramebuffer( GL_FRAMEBUFFER, m_fbo );
			glViewport( 0, 0, static_cast<GLsizei>( m_size.x ), static_cast<GLsizei>( m_size.y ) );
		}
	}
	else
	{
		if ( m_active )
		{
			size_t idx = g_fboStack.size();
			while ( idx > 0 && g_fboStack[idx - 1].owner != this )
				--idx;

			if ( idx > 0 )
			{
				const size_t pos = idx - 1;
				SavedFboState saved = g_fboStack[pos];
				if ( pos + 1 < g_fboStack.size() )
				{
					// Out-of-order deactivation: pass our saved outer state to the inner FBO
					// above us so it restores the true outer target when it later deactivates.
					g_fboStack[pos + 1].fbo = saved.fbo;
					std::memcpy( g_fboStack[pos + 1].viewport, saved.viewport, sizeof( saved.viewport ) );
					g_fboStack.erase( g_fboStack.begin() + static_cast<ptrdiff_t>( pos ) );
				}
				else
				{
					g_fboStack.pop_back();
					fe_gl::BindFramebuffer( GL_FRAMEBUFFER, static_cast<GLuint>( saved.fbo ) );
					glViewport( saved.viewport[0], saved.viewport[1], saved.viewport[2], saved.viewport[3] );
				}
			}
			else
			{
				fe_gl::BindFramebuffer( GL_FRAMEBUFFER, 0 );
			}
			m_active = false;
		}
	}

	return true;
}

void FeRenderTexture::display()
{
	setActive( false );
}

// ============================================================================
// FeRectangleShape
// ============================================================================

FeRectangleShape::FeRectangleShape( const FeVector2f &size )
	: m_size( size )
{
}

void FeRectangleShape::setSize( const FeVector2f &size )
{
	m_size = size;
}

FeFloatRect FeRectangleShape::getLocalBounds() const noexcept
{
	return FeFloatRect( 0.f, 0.f, m_size.x, m_size.y );
}

FeFloatRect FeRectangleShape::getGlobalBounds() const noexcept
{
	return getTransform().transformRect( getLocalBounds() );
}

void FeRectangleShape::draw( FeRenderTarget &target, FeRenderStates states ) const
{
	states.transform *= getTransform();
	states.texture = nullptr;

	// Fill quad
	if ( m_fillColor.a > 0 && m_size.x > 0.f && m_size.y > 0.f )
	{
		const FeVertex fillVerts[4] = {
			FeVertex( { 0.f,      0.f      }, m_fillColor ),
			FeVertex( { m_size.x, 0.f      }, m_fillColor ),
			FeVertex( { 0.f,      m_size.y }, m_fillColor ),
			FeVertex( { m_size.x, m_size.y }, m_fillColor )
		};
		target.draw( fillVerts, 4, FePrimitiveType::TriangleStrip, states );
	}

	// Mitered outline (supports positive outward and negative inset thickness)
	if ( m_outlineThickness != 0.f && m_outlineColor.a > 0 )
	{
		const float t = m_outlineThickness;
		const float ox0 = -t;
		const float oy0 = -t;
		const float ox1 = m_size.x + t;
		const float oy1 = m_size.y + t;

		const FeVertex outlineVerts[10] = {
			FeVertex( { ox0,      oy0      }, m_outlineColor ),
			FeVertex( { 0.f,      0.f      }, m_outlineColor ),
			FeVertex( { ox1,      oy0      }, m_outlineColor ),
			FeVertex( { m_size.x, 0.f      }, m_outlineColor ),
			FeVertex( { ox1,      oy1      }, m_outlineColor ),
			FeVertex( { m_size.x, m_size.y }, m_outlineColor ),
			FeVertex( { ox0,      oy1      }, m_outlineColor ),
			FeVertex( { 0.f,      m_size.y }, m_outlineColor ),
			FeVertex( { ox0,      oy0      }, m_outlineColor ),
			FeVertex( { 0.f,      0.f      }, m_outlineColor )
		};
		target.draw( outlineVerts, 10, FePrimitiveType::TriangleStrip, states );
	}
}
