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

#ifndef FE_FONT_HPP
#define FE_FONT_HPP

#include "fe_graphics.hpp"
#include "fe_file.hpp"
#include "fe_math.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

struct FT_LibraryRec_;
struct FT_FaceRec_;
struct FT_StreamRec_;

struct FeGlyph
{
	float       advance{ 0.f };
	FeFloatRect bounds{};
	FeIntRect   textureRect{};
	unsigned int pageIndex{ 0 };
};

class FeFont
{
public:
	FeFont();
	~FeFont();

	FeFont( const FeFont & ) = delete;
	FeFont &operator=( const FeFont & ) = delete;
	FeFont( FeFont &&other ) noexcept;
	FeFont &operator=( FeFont &&other ) noexcept;

	bool loadFromFile( const std::string &filename );
	bool loadFromStream( FeInputStream &stream );

	bool isLoaded() const noexcept { return m_face != nullptr; }

	const FeGlyph &getGlyph( char32_t codePoint,
	                         unsigned int characterSize,
	                         bool bold,
	                         float outlineThickness = 0.f ) const;

	float getKerning( char32_t first, char32_t second, unsigned int characterSize ) const;
	float getLineSpacing( unsigned int characterSize ) const;
	float getUnderlinePosition( unsigned int characterSize ) const;
	float getUnderlineThickness( unsigned int characterSize ) const;

	const FeTexture &getTexture( unsigned int characterSize, unsigned int pageIndex = 0 ) const;

private:
	struct Row
	{
		unsigned int width{ 0 };
		unsigned int top{ 0 };
		unsigned int height{ 0 };
	};

	struct AtlasPage
	{
		FeTexture            texture;
		std::vector<uint8_t> pixels;
		unsigned int         width{ 0 };
		unsigned int         height{ 0 };
		unsigned int         nextRow{ 0 };
		std::vector<Row>     rows;
	};

	struct SizePage
	{
		std::unordered_map<uint64_t, FeGlyph>    glyphs;
		std::vector<std::unique_ptr<AtlasPage>>  pages;
	};

	void cleanup();
	bool setCurrentSize( unsigned int characterSize ) const;
	FeGlyph loadGlyph( char32_t codePoint,
	                   unsigned int characterSize,
	                   bool bold,
	                   float outlineThickness,
	                   SizePage &sizePage ) const;
	FeIntRect findGlyphRect( SizePage &sizePage,
	                         unsigned int width,
	                         unsigned int height,
	                         unsigned int &outPageIndex ) const;
	bool initAtlasPage( AtlasPage &page, unsigned int width, unsigned int height ) const;
	bool growAtlasPage( AtlasPage &page, unsigned int newWidth, unsigned int newHeight ) const;

	FT_LibraryRec_                            *m_library{ nullptr };
	FT_FaceRec_                               *m_face{ nullptr };
	std::unique_ptr<FT_StreamRec_>             m_streamRec;
	std::unique_ptr<FeFileInputStream>         m_ownedStream;
	mutable unsigned int                       m_currentSize{ 0 };
	mutable std::unordered_map<unsigned int, SizePage> m_pages;
};

class FeTextDrawable : public FeDrawable, public FeTransformable
{
public:
	enum Style
	{
		Regular       = 0,
		Bold          = 1 << 0,
		Italic        = 1 << 1,
		Underlined    = 1 << 2,
		StrikeThrough = 1 << 3
	};

	FeTextDrawable();
	FeTextDrawable( const std::u32string &string,
	                const FeFont &font,
	                unsigned int characterSize = 30 );
	FeTextDrawable( const std::string &string,
	                const FeFont &font,
	                unsigned int characterSize = 30 );

	void setString( const std::u32string &string );
	void setString( const std::string &string );
	const std::u32string &getString() const noexcept { return m_string; }

	void setFont( const FeFont &font );
	const FeFont *getFont() const noexcept { return m_font; }

	void setCharacterSize( unsigned int size );
	unsigned int getCharacterSize() const noexcept { return m_characterSize; }

	void setLetterSpacing( float spacingFactor );
	float getLetterSpacing() const noexcept { return m_letterSpacingFactor; }

	void setLineSpacing( float spacingFactor );
	float getLineSpacing() const noexcept { return m_lineSpacingFactor; }

	void setStyle( uint32_t style );
	uint32_t getStyle() const noexcept { return m_style; }

	void setFillColor( const FeColor &color );
	const FeColor &getFillColor() const noexcept { return m_fillColor; }

	void setColor( const FeColor &color ) { setFillColor( color ); }
	const FeColor &getColor() const noexcept { return getFillColor(); }

	FeFloatRect getLocalBounds() const;
	FeFloatRect getGlobalBounds() const;
	FeVector2f findCharacterPos( std::size_t index ) const;

protected:
	void draw( FeRenderTarget &target, FeRenderStates states ) const override;

private:
	struct VertexBatch
	{
		unsigned int          pageIndex{ 0 }; // UINT32_MAX = untextured (underline/strikethrough)
		std::vector<FeVertex> vertices;
	};

	void ensureGeometryUpdate() const;
	void addLine( std::vector<FeVertex> &vertices,
	              float lineLength,
	              float lineTop,
	              const FeColor &color,
	              float offset,
	              float thickness ) const;
	void addGlyphQuad( std::vector<FeVertex> &vertices,
	                   const FeVector2f &position,
	                   const FeColor &color,
	                   const FeGlyph &glyph,
	                   float italicShear ) const;

	std::u32string           m_string;
	const FeFont            *m_font{ nullptr };
	unsigned int             m_characterSize{ 30 };
	float                    m_letterSpacingFactor{ 1.f };
	float                    m_lineSpacingFactor{ 1.f };
	uint32_t                 m_style{ Regular };
	FeColor                  m_fillColor{ FeColor::White };

	mutable std::vector<VertexBatch> m_batches;
	mutable FeFloatRect              m_bounds{};
	mutable bool                     m_geometryNeedUpdate{ false };
};

#endif // FE_FONT_HPP
