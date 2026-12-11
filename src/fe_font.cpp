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

#include "fe_font.hpp"
#include "fe_utf.hpp"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H

#include <algorithm>
#include <cmath>
#include <cstring>

namespace
{
	constexpr unsigned int ATLAS_INIT_SIZE = 256;
	constexpr unsigned int ATLAS_MAX_SIZE  = 2048;
	constexpr unsigned int ATLAS_PADDING   = 2;
	constexpr unsigned int UNTEXTURED_PAGE = 0xFFFFFFFFu;

	unsigned long ftStreamRead( FT_Stream stream,
	                            unsigned long offset,
	                            unsigned char *buffer,
	                            unsigned long count )
	{
		FeInputStream *input = static_cast<FeInputStream *>( stream->descriptor.pointer );
		if ( !input )
			return ( count == 0 ) ? 1 : 0;

		if ( input->seek( static_cast<int64_t>( offset ) ) != static_cast<int64_t>( offset ) )
			return ( count == 0 ) ? 1 : 0;

		if ( count > 0 )
		{
			const int64_t bytesRead = input->read( buffer, static_cast<int64_t>( count ) );
			return ( bytesRead > 0 ) ? static_cast<unsigned long>( bytesRead ) : 0;
		}

		return 0;
	}

	void ftStreamClose( FT_Stream )
	{
	}

	uint64_t makeGlyphKey( char32_t codePoint, bool bold ) noexcept
	{
		return ( static_cast<uint64_t>( codePoint ) << 1 ) | ( bold ? 1ULL : 0ULL );
	}
} // namespace

// ============================================================================
// FeFont
// ============================================================================

FeFont::FeFont() = default;

FeFont::~FeFont()
{
	cleanup();
}

FeFont::FeFont( FeFont &&other ) noexcept
	: m_library( other.m_library ),
	  m_face( other.m_face ),
	  m_streamRec( std::move( other.m_streamRec ) ),
	  m_ownedStream( std::move( other.m_ownedStream ) ),
	  m_currentSize( other.m_currentSize ),
	  m_pages( std::move( other.m_pages ) )
{
	other.m_library = nullptr;
	other.m_face = nullptr;
	other.m_currentSize = 0;
}

FeFont &FeFont::operator=( FeFont &&other ) noexcept
{
	if ( this != &other )
	{
		cleanup();
		m_library = other.m_library;
		m_face = other.m_face;
		m_streamRec = std::move( other.m_streamRec );
		m_ownedStream = std::move( other.m_ownedStream );
		m_currentSize = other.m_currentSize;
		m_pages = std::move( other.m_pages );

		other.m_library = nullptr;
		other.m_face = nullptr;
		other.m_currentSize = 0;
	}
	return *this;
}

void FeFont::cleanup()
{
	m_pages.clear();
	m_currentSize = 0;

	if ( m_face )
	{
		FT_Done_Face( m_face );
		m_face = nullptr;
	}
	if ( m_library )
	{
		FT_Done_FreeType( m_library );
		m_library = nullptr;
	}

	m_streamRec.reset();
	m_ownedStream.reset();
}

bool FeFont::loadFromFile( const std::string &filename )
{
	auto fileStream = std::make_unique<FeFileInputStream>( filename );
	if ( fileStream->getSize() < 0 )
		return false;

	if ( !loadFromStream( *fileStream ) )
		return false;

	m_ownedStream = std::move( fileStream );
	return true;
}

bool FeFont::loadFromStream( FeInputStream &stream )
{
	cleanup();

	const int64_t streamSize = stream.getSize();
	if ( streamSize <= 0 )
		return false;

	stream.seek( 0 );

	FT_Library library = nullptr;
	if ( FT_Init_FreeType( &library ) != 0 )
		return false;

	auto streamRec = std::make_unique<FT_StreamRec>();
	std::memset( streamRec.get(), 0, sizeof( FT_StreamRec ) );
	streamRec->base = nullptr;
	streamRec->size = static_cast<unsigned long>( streamSize );
	streamRec->pos = 0;
	streamRec->descriptor.pointer = &stream;
	streamRec->read = &ftStreamRead;
	streamRec->close = &ftStreamClose;

	FT_Open_Args args{};
	args.flags = FT_OPEN_STREAM;
	args.stream = streamRec.get();

	FT_Face face = nullptr;
	if ( FT_Open_Face( library, &args, 0, &face ) != 0 )
	{
		FT_Done_FreeType( library );
		return false;
	}

	if ( FT_Select_Charmap( face, FT_ENCODING_UNICODE ) != 0 )
	{
		FT_Done_Face( face );
		FT_Done_FreeType( library );
		return false;
	}

	m_library = library;
	m_face = face;
	m_streamRec = std::move( streamRec );
	m_currentSize = 0;

	return true;
}

bool FeFont::setCurrentSize( unsigned int characterSize ) const
{
	if ( !m_face || characterSize == 0 )
		return false;

	if ( m_currentSize == characterSize )
		return true;

	FT_Error err = 0;
	if ( !FT_IS_SCALABLE( m_face ) && m_face->num_fixed_sizes > 0 )
	{
		int bestIdx = 0;
		int bestDiff = std::abs( static_cast<int>( characterSize ) - static_cast<int>( m_face->available_sizes[0].height ) );
		for ( int i = 1; i < m_face->num_fixed_sizes; ++i )
		{
			const int diff = std::abs( static_cast<int>( characterSize ) - static_cast<int>( m_face->available_sizes[i].height ) );
			if ( diff < bestDiff )
			{
				bestDiff = diff;
				bestIdx = i;
			}
		}
		err = FT_Select_Size( m_face, bestIdx );
	}
	else
	{
		err = FT_Set_Pixel_Sizes( m_face, 0, characterSize );
	}

	if ( err != 0 )
		return false;

	m_currentSize = characterSize;
	return true;
}

const FeGlyph &FeFont::getGlyph( char32_t codePoint,
                                 unsigned int characterSize,
                                 bool bold,
                                 float outlineThickness ) const
{
	static const FeGlyph emptyGlyph{};

	if ( !m_face || characterSize == 0 )
		return emptyGlyph;

	SizePage &sizePage = m_pages[characterSize];
	const uint64_t key = makeGlyphKey( codePoint, bold );

	auto it = sizePage.glyphs.find( key );
	if ( it != sizePage.glyphs.end() )
		return it->second;

	FeGlyph glyph = loadGlyph( codePoint, characterSize, bold, outlineThickness, sizePage );
	auto [insertedIt, ok] = sizePage.glyphs.emplace( key, glyph );
	(void)ok;
	return insertedIt->second;
}

FeGlyph FeFont::loadGlyph( char32_t codePoint,
                           unsigned int characterSize,
                           bool bold,
                           float /*outlineThickness*/,
                           SizePage &sizePage ) const
{
	FeGlyph glyph{};

	if ( !setCurrentSize( characterSize ) )
		return glyph;

	if ( FT_Load_Char( m_face, static_cast<FT_ULong>( codePoint ),
	                   FT_LOAD_TARGET_NORMAL | FT_LOAD_FORCE_AUTOHINT ) != 0 )
		return glyph;

	if ( bold && m_face->glyph->format == FT_GLYPH_FORMAT_OUTLINE )
		FT_Outline_Embolden( &m_face->glyph->outline, 1 << 6 );

	if ( FT_Render_Glyph( m_face->glyph, FT_RENDER_MODE_NORMAL ) != 0 )
		return glyph;

	glyph.advance = static_cast<float>( m_face->glyph->metrics.horiAdvance ) / 64.f;
	if ( bold )
		glyph.advance += 1.0f;

	const FT_Bitmap &bitmap = m_face->glyph->bitmap;
	const unsigned int w = bitmap.width;
	const unsigned int h = bitmap.rows;

	glyph.bounds.left   = static_cast<float>( m_face->glyph->bitmap_left );
	glyph.bounds.top    = static_cast<float>( -m_face->glyph->bitmap_top );
	glyph.bounds.width  = static_cast<float>( w );
	glyph.bounds.height = static_cast<float>( h );

	if ( w > 0 && h > 0 && bitmap.buffer != nullptr )
	{
		unsigned int pageIndex = 0;
		const FeIntRect rect = findGlyphRect( sizePage, w, h, pageIndex );
		if ( rect.width > 0 && rect.height > 0 && pageIndex < sizePage.pages.size() )
		{
			glyph.textureRect = rect;
			glyph.pageIndex = pageIndex;

			AtlasPage &page = *sizePage.pages[pageIndex];
			std::vector<uint8_t> glyphRgba( static_cast<size_t>( w ) * h * 4, 255 );

			const int pitch = bitmap.pitch;
			for ( unsigned int y = 0; y < h; ++y )
			{
				const uint8_t *srcRow = ( pitch >= 0 )
					? ( bitmap.buffer + static_cast<size_t>( y ) * pitch )
					: ( bitmap.buffer + static_cast<size_t>( h - 1 - y ) * ( -pitch ) );

				for ( unsigned int x = 0; x < w; ++x )
				{
					const size_t dstIdx = ( static_cast<size_t>( y ) * w + x ) * 4;
					if ( bitmap.pixel_mode == FT_PIXEL_MODE_GRAY )
					{
						glyphRgba[dstIdx + 0] = 255;
						glyphRgba[dstIdx + 1] = 255;
						glyphRgba[dstIdx + 2] = 255;
						glyphRgba[dstIdx + 3] = srcRow[x];
					}
					else if ( bitmap.pixel_mode == FT_PIXEL_MODE_MONO )
					{
						const uint8_t bit = ( srcRow[x >> 3] >> ( 7 - ( x & 7 ) ) ) & 1;
						glyphRgba[dstIdx + 0] = 255;
						glyphRgba[dstIdx + 1] = 255;
						glyphRgba[dstIdx + 2] = 255;
						glyphRgba[dstIdx + 3] = bit ? 255 : 0;
					}
					else if ( bitmap.pixel_mode == FT_PIXEL_MODE_BGRA )
					{
						const size_t srcIdx = static_cast<size_t>( x ) * 4;
						glyphRgba[dstIdx + 0] = srcRow[srcIdx + 2];
						glyphRgba[dstIdx + 1] = srcRow[srcIdx + 1];
						glyphRgba[dstIdx + 2] = srcRow[srcIdx + 0];
						glyphRgba[dstIdx + 3] = srcRow[srcIdx + 3];
					}
					else
					{
						glyphRgba[dstIdx + 3] = srcRow[x];
					}
				}

				const size_t pageRowOffset =
					( static_cast<size_t>( rect.top + y ) * page.width + rect.left ) * 4;
				std::memcpy( &page.pixels[pageRowOffset],
				             &glyphRgba[static_cast<size_t>( y ) * w * 4],
				             static_cast<size_t>( w ) * 4 );
			}

			page.texture.update( glyphRgba.data(),
			                     w,
			                     h,
			                     static_cast<unsigned int>( rect.left ),
			                     static_cast<unsigned int>( rect.top ) );
		}
	}

	return glyph;
}

bool FeFont::initAtlasPage( AtlasPage &page, unsigned int width, unsigned int height ) const
{
	page.width = width;
	page.height = height;
	page.nextRow = ATLAS_PADDING;
	page.rows.clear();
	page.pixels.resize( static_cast<size_t>( width ) * height * 4 );

	for ( size_t i = 0; i < page.pixels.size(); i += 4 )
	{
		page.pixels[i + 0] = 255;
		page.pixels[i + 1] = 255;
		page.pixels[i + 2] = 255;
		page.pixels[i + 3] = 0;
	}

	if ( !page.texture.loadFromPixels( width, height, page.pixels.data() ) )
		return false;

	page.texture.setSmooth( true );
	return true;
}

bool FeFont::growAtlasPage( AtlasPage &page, unsigned int newWidth, unsigned int newHeight ) const
{
	if ( newWidth <= page.width && newHeight <= page.height )
		return true;

	std::vector<uint8_t> newPixels( static_cast<size_t>( newWidth ) * newHeight * 4 );
	for ( size_t i = 0; i < newPixels.size(); i += 4 )
	{
		newPixels[i + 0] = 255;
		newPixels[i + 1] = 255;
		newPixels[i + 2] = 255;
		newPixels[i + 3] = 0;
	}

	const size_t oldRowBytes = static_cast<size_t>( page.width ) * 4;
	for ( unsigned int y = 0; y < page.height; ++y )
	{
		std::memcpy( &newPixels[static_cast<size_t>( y ) * newWidth * 4],
		             &page.pixels[static_cast<size_t>( y ) * page.width * 4],
		             oldRowBytes );
	}

	if ( !page.texture.loadFromPixels( newWidth, newHeight, newPixels.data() ) )
		return false;

	page.texture.setSmooth( true );
	page.pixels.swap( newPixels );
	page.width = newWidth;
	page.height = newHeight;
	return true;
}

FeIntRect FeFont::findGlyphRect( SizePage &sizePage,
                                 unsigned int width,
                                 unsigned int height,
                                 unsigned int &outPageIndex ) const
{
	const unsigned int paddedW = width + ATLAS_PADDING;
	const unsigned int paddedH = height + ATLAS_PADDING;

	auto tryPackInPage = [&]( AtlasPage &page ) -> FeIntRect
	{
		Row *bestRow = nullptr;
		float bestRatio = 0.f;

		for ( Row &row : page.rows )
		{
			if ( row.width + paddedW <= page.width && height <= row.height )
			{
				const float ratio = static_cast<float>( height ) / static_cast<float>( row.height );
				if ( ratio >= 0.7f && ratio > bestRatio )
				{
					bestRatio = ratio;
					bestRow = &row;
				}
			}
		}

		if ( !bestRow && ( page.nextRow + paddedH <= page.height ) && ( ATLAS_PADDING + paddedW <= page.width ) )
		{
			Row newRow{};
			newRow.width = ATLAS_PADDING;
			newRow.top = page.nextRow;
			newRow.height = height;
			page.nextRow += paddedH;
			page.rows.push_back( newRow );
			bestRow = &page.rows.back();
		}

		if ( bestRow )
		{
			FeIntRect rect(
				static_cast<int>( bestRow->width ),
				static_cast<int>( bestRow->top ),
				static_cast<int>( width ),
				static_cast<int>( height ) );
			bestRow->width += paddedW;
			return rect;
		}

		return FeIntRect{};
	};

	for ( size_t pIdx = 0; pIdx < sizePage.pages.size(); ++pIdx )
	{
		AtlasPage &page = *sizePage.pages[pIdx];
		FeIntRect rect = tryPackInPage( page );
		if ( rect.width > 0 )
		{
			outPageIndex = static_cast<unsigned int>( pIdx );
			return rect;
		}

		// Try growing this page up to ATLAS_MAX_SIZE (or larger if a single glyph requires it)
		const unsigned int targetMinW = std::max( ATLAS_MAX_SIZE, paddedW + ATLAS_PADDING * 2 );
		const unsigned int targetMinH = std::max( ATLAS_MAX_SIZE, paddedH + ATLAS_PADDING * 2 );
		while ( page.width < targetMinW || page.height < targetMinH )
		{
			const unsigned int nextW = std::min( page.width * 2, std::max( ATLAS_MAX_SIZE, paddedW + ATLAS_PADDING * 2 ) );
			const unsigned int nextH = std::min( page.height * 2, std::max( ATLAS_MAX_SIZE, paddedH + ATLAS_PADDING * 2 ) );
			if ( nextW == page.width && nextH == page.height )
				break;

			if ( !growAtlasPage( page, nextW, nextH ) )
				break;

			rect = tryPackInPage( page );
			if ( rect.width > 0 )
			{
				outPageIndex = static_cast<unsigned int>( pIdx );
				return rect;
			}
		}
	}

	// Allocate a new atlas page
	unsigned int initW = ATLAS_INIT_SIZE;
	unsigned int initH = ATLAS_INIT_SIZE;
	while ( initW < paddedW + ATLAS_PADDING * 2 )
		initW *= 2;
	while ( initH < paddedH + ATLAS_PADDING * 2 )
		initH *= 2;

	auto newPage = std::make_unique<AtlasPage>();
	if ( !initAtlasPage( *newPage, initW, initH ) )
		return FeIntRect{};

	FeIntRect rect = tryPackInPage( *newPage );
	outPageIndex = static_cast<unsigned int>( sizePage.pages.size() );
	sizePage.pages.push_back( std::move( newPage ) );
	return rect;
}

float FeFont::getKerning( char32_t first, char32_t second, unsigned int characterSize ) const
{
	if ( !m_face || first == 0 || second == 0 || characterSize == 0 )
		return 0.f;

	if ( !FT_HAS_KERNING( m_face ) )
		return 0.f;

	if ( !setCurrentSize( characterSize ) )
		return 0.f;

	const FT_UInt index1 = FT_Get_Char_Index( m_face, static_cast<FT_ULong>( first ) );
	const FT_UInt index2 = FT_Get_Char_Index( m_face, static_cast<FT_ULong>( second ) );

	FT_Vector kerning{};
	FT_Get_Kerning( m_face, index1, index2, FT_KERNING_DEFAULT, &kerning );

	if ( !FT_IS_SCALABLE( m_face ) )
		return static_cast<float>( kerning.x );

	return static_cast<float>( kerning.x ) / static_cast<float>( 1 << 6 );
}

float FeFont::getLineSpacing( unsigned int characterSize ) const
{
	if ( !m_face || characterSize == 0 )
		return 0.f;

	if ( !setCurrentSize( characterSize ) )
		return 0.f;

	return static_cast<float>( m_face->size->metrics.height ) / static_cast<float>( 1 << 6 );
}

float FeFont::getUnderlinePosition( unsigned int characterSize ) const
{
	if ( !m_face || characterSize == 0 )
		return 0.f;

	if ( !FT_IS_SCALABLE( m_face ) )
		return static_cast<float>( characterSize ) / 10.f;

	if ( !setCurrentSize( characterSize ) )
		return 0.f;

	return -static_cast<float>( FT_MulFix( m_face->underline_position, m_face->size->metrics.y_scale ) )
		/ static_cast<float>( 1 << 6 );
}

float FeFont::getUnderlineThickness( unsigned int characterSize ) const
{
	if ( !m_face || characterSize == 0 )
		return 0.f;

	if ( !FT_IS_SCALABLE( m_face ) )
		return static_cast<float>( characterSize ) / 14.f;

	if ( !setCurrentSize( characterSize ) )
		return 0.f;

	return static_cast<float>( FT_MulFix( m_face->underline_thickness, m_face->size->metrics.y_scale ) )
		/ static_cast<float>( 1 << 6 );
}

const FeTexture &FeFont::getTexture( unsigned int characterSize, unsigned int pageIndex ) const
{
	static const FeTexture emptyTexture{};

	auto it = m_pages.find( characterSize );
	if ( it == m_pages.end() || pageIndex >= it->second.pages.size() )
		return emptyTexture;

	return it->second.pages[pageIndex]->texture;
}

// ============================================================================
// FeTextDrawable
// ============================================================================

FeTextDrawable::FeTextDrawable() = default;

FeTextDrawable::FeTextDrawable( const std::u32string &string,
                                const FeFont &font,
                                unsigned int characterSize )
	: m_string( string ),
	  m_font( &font ),
	  m_characterSize( characterSize ),
	  m_geometryNeedUpdate( true )
{
}

FeTextDrawable::FeTextDrawable( const std::string &string,
                                const FeFont &font,
                                unsigned int characterSize )
	: m_string( FeUtf::utf8_to_utf32( string ) ),
	  m_font( &font ),
	  m_characterSize( characterSize ),
	  m_geometryNeedUpdate( true )
{
}

void FeTextDrawable::setString( const std::u32string &string )
{
	if ( m_string != string )
	{
		m_string = string;
		m_geometryNeedUpdate = true;
	}
}

void FeTextDrawable::setString( const std::string &string )
{
	setString( FeUtf::utf8_to_utf32( string ) );
}

void FeTextDrawable::setFont( const FeFont &font )
{
	if ( m_font != &font )
	{
		m_font = &font;
		m_geometryNeedUpdate = true;
	}
}

void FeTextDrawable::setCharacterSize( unsigned int size )
{
	if ( m_characterSize != size )
	{
		m_characterSize = size;
		m_geometryNeedUpdate = true;
	}
}

void FeTextDrawable::setLetterSpacing( float spacingFactor )
{
	if ( m_letterSpacingFactor != spacingFactor )
	{
		m_letterSpacingFactor = spacingFactor;
		m_geometryNeedUpdate = true;
	}
}

void FeTextDrawable::setLineSpacing( float spacingFactor )
{
	if ( m_lineSpacingFactor != spacingFactor )
	{
		m_lineSpacingFactor = spacingFactor;
		m_geometryNeedUpdate = true;
	}
}

void FeTextDrawable::setStyle( uint32_t style )
{
	if ( m_style != style )
	{
		m_style = style;
		m_geometryNeedUpdate = true;
	}
}

void FeTextDrawable::setFillColor( const FeColor &color )
{
	if ( m_fillColor != color )
	{
		m_fillColor = color;
		for ( auto &batch : m_batches )
		{
			for ( auto &v : batch.vertices )
				v.color = m_fillColor;
		}
	}
}

FeFloatRect FeTextDrawable::getLocalBounds() const
{
	ensureGeometryUpdate();
	return m_bounds;
}

FeFloatRect FeTextDrawable::getGlobalBounds() const
{
	return getTransform().transformRect( getLocalBounds() );
}

FeVector2f FeTextDrawable::findCharacterPos( std::size_t index ) const
{
	if ( !m_font )
		return FeVector2f( 0.f, 0.f );

	if ( index > m_string.size() )
		index = m_string.size();

	const bool isBold = ( m_style & Bold ) != 0;
	const float whitespaceWidth = m_font->getGlyph( U' ', m_characterSize, isBold ).advance;
	const float letterSpacing = ( whitespaceWidth / 3.f ) * ( m_letterSpacingFactor - 1.f );
	const float adjustedWhitespace = whitespaceWidth + letterSpacing;
	const float vspace = m_font->getLineSpacing( m_characterSize ) * m_lineSpacingFactor;

	FeVector2f position( 0.f, 0.f );
	char32_t prevChar = 0;

	for ( std::size_t i = 0; i < index; ++i )
	{
		const char32_t curChar = m_string[i];

		position.x += m_font->getKerning( prevChar, curChar, m_characterSize );
		prevChar = curChar;

		switch ( curChar )
		{
			case U' ':  position.x += adjustedWhitespace; continue;
			case U'\t': position.x += adjustedWhitespace * 4.f; continue;
			case U'\n': position.y += vspace; position.x = 0.f; continue;
			default:    break;
		}

		position.x += m_font->getGlyph( curChar, m_characterSize, isBold ).advance + letterSpacing;
	}

	return getTransform().transformPoint( position );
}

void FeTextDrawable::draw( FeRenderTarget &target, FeRenderStates states ) const
{
	if ( !m_font )
		return;

	ensureGeometryUpdate();

	states.transform.combine( getTransform() );

	for ( const auto &batch : m_batches )
	{
		if ( batch.vertices.empty() )
			continue;

		FeRenderStates batchStates = states;
		if ( batch.pageIndex == UNTEXTURED_PAGE )
			batchStates.texture = nullptr;
		else
			batchStates.texture = &m_font->getTexture( m_characterSize, batch.pageIndex );

		target.draw( batch.vertices.data(), batch.vertices.size(), FePrimitiveType::Triangles, batchStates );
	}
}

void FeTextDrawable::addLine( std::vector<FeVertex> &vertices,
                              float lineLength,
                              float lineTop,
                              const FeColor &color,
                              float offset,
                              float thickness ) const
{
	const float top    = std::floor( lineTop + offset - ( thickness / 2.f ) + 0.5f );
	const float bottom = top + std::floor( thickness + 0.5f );

	const FeVertex v0( FeVector2f( 0.f,        top ),    color );
	const FeVertex v1( FeVector2f( lineLength, top ),    color );
	const FeVertex v2( FeVector2f( lineLength, bottom ), color );
	const FeVertex v3( FeVector2f( 0.f,        bottom ), color );

	vertices.push_back( v0 );
	vertices.push_back( v1 );
	vertices.push_back( v2 );
	vertices.push_back( v0 );
	vertices.push_back( v2 );
	vertices.push_back( v3 );
}

void FeTextDrawable::addGlyphQuad( std::vector<FeVertex> &vertices,
                                   const FeVector2f &position,
                                   const FeColor &color,
                                   const FeGlyph &glyph,
                                   float italicShear ) const
{
	const float left   = glyph.bounds.left;
	const float top    = glyph.bounds.top;
	const float right  = glyph.bounds.left + glyph.bounds.width;
	const float bottom = glyph.bounds.top + glyph.bounds.height;

	const float u1 = static_cast<float>( glyph.textureRect.left );
	const float v1 = static_cast<float>( glyph.textureRect.top );
	const float u2 = static_cast<float>( glyph.textureRect.left + glyph.textureRect.width );
	const float v2 = static_cast<float>( glyph.textureRect.top + glyph.textureRect.height );

	const FeVertex p0( FeVector2f( position.x + left  - italicShear * top,    position.y + top ),    color, FeVector2f( u1, v1 ) );
	const FeVertex p1( FeVector2f( position.x + right - italicShear * top,    position.y + top ),    color, FeVector2f( u2, v1 ) );
	const FeVertex p2( FeVector2f( position.x + right - italicShear * bottom, position.y + bottom ), color, FeVector2f( u2, v2 ) );
	const FeVertex p3( FeVector2f( position.x + left  - italicShear * bottom, position.y + bottom ), color, FeVector2f( u1, v2 ) );

	vertices.push_back( p0 );
	vertices.push_back( p1 );
	vertices.push_back( p2 );
	vertices.push_back( p0 );
	vertices.push_back( p2 );
	vertices.push_back( p3 );
}

void FeTextDrawable::ensureGeometryUpdate() const
{
	if ( !m_geometryNeedUpdate )
		return;

	m_geometryNeedUpdate = false;
	m_batches.clear();
	m_bounds = FeFloatRect{};

	if ( !m_font || m_string.empty() )
		return;

	const bool isBold          = ( m_style & Bold ) != 0;
	const bool isUnderlined    = ( m_style & Underlined ) != 0;
	const bool isStrikeThrough = ( m_style & StrikeThrough ) != 0;
	const float italicShear    = ( m_style & Italic ) ? 0.209f : 0.f;

	const float whitespaceWidth    = m_font->getGlyph( U' ', m_characterSize, isBold ).advance;
	const float letterSpacing      = ( whitespaceWidth / 3.f ) * ( m_letterSpacingFactor - 1.f );
	const float adjustedWhitespace = whitespaceWidth + letterSpacing;
	const float vspace             = m_font->getLineSpacing( m_characterSize ) * m_lineSpacingFactor;

	const float underlineOffset    = m_font->getUnderlinePosition( m_characterSize );
	const float underlineThickness = m_font->getUnderlineThickness( m_characterSize );
	const FeFloatRect xBounds      = m_font->getGlyph( U'x', m_characterSize, isBold ).bounds;
	const float strikeThroughOffset = xBounds.top + xBounds.height / 2.f;

	auto getBatch = [&]( unsigned int pageIndex ) -> std::vector<FeVertex> &
	{
		for ( auto &b : m_batches )
		{
			if ( b.pageIndex == pageIndex )
				return b.vertices;
		}
		m_batches.push_back( VertexBatch{ pageIndex, {} } );
		return m_batches.back().vertices;
	};

	float x = 0.f;
	float y = static_cast<float>( m_characterSize );

	float minX = static_cast<float>( m_characterSize );
	float minY = static_cast<float>( m_characterSize );
	float maxX = 0.f;
	float maxY = 0.f;

	char32_t prevChar = 0;

	for ( std::size_t i = 0; i < m_string.size(); ++i )
	{
		const char32_t curChar = m_string[i];

		if ( curChar == U'\r' )
			continue;

		x += m_font->getKerning( prevChar, curChar, m_characterSize );
		prevChar = curChar;

		if ( curChar == U' ' || curChar == U'\n' || curChar == U'\t' )
		{
			minX = std::min( minX, x );
			minY = std::min( minY, y );

			switch ( curChar )
			{
				case U' ':
					x += adjustedWhitespace;
					break;
				case U'\t':
					x += adjustedWhitespace * 4.f;
					break;
				case U'\n':
					if ( isUnderlined )
						addLine( getBatch( UNTEXTURED_PAGE ), x, y, m_fillColor, underlineOffset, underlineThickness );
					if ( isStrikeThrough )
						addLine( getBatch( UNTEXTURED_PAGE ), x, y, m_fillColor, strikeThroughOffset, underlineThickness );
					y += vspace;
					x = 0.f;
					break;
				default:
					break;
			}

			maxX = std::max( maxX, x );
			maxY = std::max( maxY, y );
			continue;
		}

		const FeGlyph &glyph = m_font->getGlyph( curChar, m_characterSize, isBold );

		if ( glyph.bounds.width > 0.f && glyph.bounds.height > 0.f )
		{
			addGlyphQuad( getBatch( glyph.pageIndex ),
			              FeVector2f( x, y ),
			              m_fillColor,
			              glyph,
			              italicShear );

			const float left   = glyph.bounds.left;
			const float top    = glyph.bounds.top;
			const float right  = glyph.bounds.left + glyph.bounds.width;
			const float bottom = glyph.bounds.top + glyph.bounds.height;

			minX = std::min( minX, x + left - italicShear * bottom );
			maxX = std::max( maxX, x + right - italicShear * top );
			minY = std::min( minY, y + top );
			maxY = std::max( maxY, y + bottom );
		}

		x += glyph.advance + letterSpacing;
	}

	if ( isUnderlined && x > 0.f )
		addLine( getBatch( UNTEXTURED_PAGE ), x, y, m_fillColor, underlineOffset, underlineThickness );
	if ( isStrikeThrough && x > 0.f )
		addLine( getBatch( UNTEXTURED_PAGE ), x, y, m_fillColor, strikeThroughOffset, underlineThickness );

	if ( maxX > minX && maxY > minY )
		m_bounds = FeFloatRect( minX, minY, maxX - minX, maxY - minY );
	else
		m_bounds = FeFloatRect{};
}
