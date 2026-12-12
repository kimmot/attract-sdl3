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

#ifndef FE_GRAPHICS_HPP
#define FE_GRAPHICS_HPP

#include "fe_math.hpp"
#include "fe_file.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

class FeTexture;
class FeShaderProgram;
class FeRenderTarget;

enum class FePrimitiveType
{
	Triangles,
	TriangleStrip,
	TriangleFan,
	Lines,
	LineStrip,
	Points
};

struct FeVertex
{
	FeVector2f position{ 0.f, 0.f };
	FeColor    color{ FeColor::White };
	FeVector2f texCoords{ 0.f, 0.f };

	constexpr FeVertex() noexcept = default;
	constexpr FeVertex( const FeVector2f &pos,
	                    const FeColor &col = FeColor::White,
	                    const FeVector2f &uv = FeVector2f( 0.f, 0.f ) ) noexcept
		: position( pos ), color( col ), texCoords( uv )
	{
	}
	constexpr FeVertex( const FeVector2f &pos, const FeVector2f &uv ) noexcept
		: position( pos ), color( FeColor::White ), texCoords( uv )
	{
	}
};

struct FeBlendMode
{
	enum Factor
	{
		Zero,
		One,
		SrcColor,
		OneMinusSrcColor,
		DstColor,
		OneMinusDstColor,
		SrcAlpha,
		OneMinusSrcAlpha,
		DstAlpha,
		OneMinusDstAlpha
	};

	enum Equation
	{
		Add,
		Subtract,
		ReverseSubtract
	};

	Factor   colorSrcFactor{ SrcAlpha };
	Factor   colorDstFactor{ OneMinusSrcAlpha };
	Equation colorEquation{ Add };
	Factor   alphaSrcFactor{ One };
	Factor   alphaDstFactor{ OneMinusSrcAlpha };
	Equation alphaEquation{ Add };

	constexpr FeBlendMode() noexcept = default;
	constexpr FeBlendMode( Factor src, Factor dst, Equation eq = Add ) noexcept
		: colorSrcFactor( src ), colorDstFactor( dst ), colorEquation( eq ),
		  alphaSrcFactor( src ), alphaDstFactor( dst ), alphaEquation( eq )
	{
	}
	constexpr FeBlendMode( Factor cSrc, Factor cDst, Equation cEq,
	                       Factor aSrc, Factor aDst, Equation aEq ) noexcept
		: colorSrcFactor( cSrc ), colorDstFactor( cDst ), colorEquation( cEq ),
		  alphaSrcFactor( aSrc ), alphaDstFactor( aDst ), alphaEquation( aEq )
	{
	}
};

inline constexpr FeBlendMode FeBlendAlpha{
	FeBlendMode::SrcAlpha, FeBlendMode::OneMinusSrcAlpha, FeBlendMode::Add,
	FeBlendMode::One,      FeBlendMode::OneMinusSrcAlpha, FeBlendMode::Add
};
inline constexpr FeBlendMode FeBlendAdd{
	FeBlendMode::SrcAlpha, FeBlendMode::One, FeBlendMode::Add,
	FeBlendMode::One,      FeBlendMode::One, FeBlendMode::Add
};
inline constexpr FeBlendMode FeBlendMultiply{
	FeBlendMode::DstColor, FeBlendMode::Zero, FeBlendMode::Add
};
inline constexpr FeBlendMode FeBlendNone{
	FeBlendMode::One, FeBlendMode::Zero, FeBlendMode::Add
};

struct FeRenderStates
{
	FeBlendMode            blendMode{ FeBlendAlpha };
	FeTransform            transform{};
	const FeTexture       *texture{ nullptr };
	const FeShaderProgram *shader{ nullptr };

	constexpr FeRenderStates() noexcept = default;
	constexpr FeRenderStates( const FeBlendMode &bm ) noexcept
		: blendMode( bm ) {}
	constexpr FeRenderStates( const FeTransform &tx ) noexcept
		: transform( tx ) {}
	constexpr FeRenderStates( const FeTexture *tex ) noexcept
		: texture( tex ) {}
	constexpr FeRenderStates( const FeShaderProgram *sh ) noexcept
		: shader( sh ) {}
	constexpr FeRenderStates( const FeBlendMode &bm,
	                          const FeTransform &tx,
	                          const FeTexture *tex,
	                          const FeShaderProgram *sh ) noexcept
		: blendMode( bm ), transform( tx ), texture( tex ), shader( sh ) {}

	static const FeRenderStates Default;
};

class FeDrawable
{
public:
	virtual ~FeDrawable() = default;

protected:
	friend class FeRenderTarget;
	virtual void draw( FeRenderTarget &target, FeRenderStates states ) const = 0;
};

class FeTexture
{
public:
	FeTexture();
	~FeTexture();

	FeTexture( const FeTexture &other );
	FeTexture &operator=( const FeTexture &other );
	FeTexture( FeTexture &&other ) noexcept;
	FeTexture &operator=( FeTexture &&other ) noexcept;

	bool create( unsigned int width, unsigned int height );
	bool loadFromPixels( unsigned int width, unsigned int height, const uint8_t *rgba );
	void update( const uint8_t *rgba );
	void update( const uint8_t *rgba, unsigned int width, unsigned int height, unsigned int x, unsigned int y );

	FeVector2u getSize() const noexcept { return m_size; }

	void setSmooth( bool smooth );
	bool isSmooth() const noexcept { return m_smooth; }

	void setRepeated( bool repeated );
	bool isRepeated() const noexcept { return m_repeated; }

	bool generateMipmap();

	void setFlipped( bool flipped ) noexcept { m_pixelsFlipped = flipped; }
	bool isFlipped() const noexcept { return m_pixelsFlipped; }

	// Writes a 4x4 column-major pixel-to-UV matrix into out[16]
	void getTextureMatrix( float out[16] ) const noexcept;

	// Reads RGBA pixels (top-to-bottom) via FBO + glReadPixels
	bool copyToPixels( std::vector<uint8_t> &rgbaOut, unsigned int &width, unsigned int &height ) const;
	bool saveToFile( const std::string &filename ) const;

	static bool savePixelsToPng( const std::string &filename,
	                             const uint8_t *rgba,
	                             unsigned int width,
	                             unsigned int height );

	unsigned int getNativeHandle() const noexcept { return m_texture; }

private:
	friend class FeRenderTexture;
	void destroy();
	void applyParameters();

	unsigned int m_texture{ 0 };
	FeVector2u   m_size{ 0, 0 };
	bool         m_smooth{ false };
	bool         m_repeated{ false };
	bool         m_hasMipmap{ false };
	bool         m_pixelsFlipped{ false };
};

class FeShaderProgram
{
public:
	enum Type
	{
		Vertex,
		Fragment
	};

	struct CurrentTextureType {};
	static constexpr CurrentTextureType CurrentTexture{};

	FeShaderProgram();
	~FeShaderProgram();

	FeShaderProgram( const FeShaderProgram & ) = delete;
	FeShaderProgram &operator=( const FeShaderProgram & ) = delete;

	bool loadFromFile( const std::string &filename, Type type );
	bool loadFromFile( const std::string &vertexFilename, const std::string &fragmentFilename );

	bool loadFromMemory( const std::string &shader, Type type );
	bool loadFromMemory( const std::string &vertexShader, const std::string &fragmentShader );

	bool loadFromStream( FeInputStream &stream, Type type );
	bool loadFromStream( FeInputStream &vertexStream, FeInputStream &fragmentStream );

	void setUniform( const char *name, float x );
	void setUniform( const char *name, float x, float y );
	void setUniform( const char *name, float x, float y, float z );
	void setUniform( const char *name, float x, float y, float z, float w );
	void setUniform( const char *name, const FeVector2f &v );
	void setUniform( const char *name, const FeVector3f &v );
	void setUniform( const char *name, const FeTexture &texture );
	void setUniform( const char *name, CurrentTextureType );

	unsigned int getNativeHandle() const noexcept { return m_program; }
	bool isLoaded() const noexcept { return m_program != 0; }

	static bool isAvailable();

	// Used internally by FeRenderTarget::draw
	void bind( const float mvp[16], const float texMatrix[16], const FeTexture *currentTex ) const;
	void unbind() const;

private:
	bool compileAndLink( const std::string *vertSrc, const std::string *fragSrc );
	void destroy();

	unsigned int m_program{ 0 };
	int          m_mvpLoc{ -1 };
	int          m_texMatrixLoc{ -1 };
	std::string  m_currentTextureUniform;
	std::vector<std::pair<std::string, const FeTexture *>> m_textureBindings;
};

class FeRenderTarget
{
public:
	FeRenderTarget();
	virtual ~FeRenderTarget();

	FeRenderTarget( const FeRenderTarget & ) = delete;
	FeRenderTarget &operator=( const FeRenderTarget & ) = delete;

	void clear( const FeColor &color = FeColor::Black );

	void draw( const FeDrawable &drawable,
	           const FeRenderStates &states = FeRenderStates::Default );

	void draw( const FeVertex *vertices,
	           size_t vertexCount,
	           FePrimitiveType type,
	           const FeRenderStates &states = FeRenderStates::Default );

	virtual FeVector2u getSize() const = 0;
	virtual bool setActive( bool active = true );

	void setOrtho( float left, float right, float bottom, float top );
	void setSize( const FeVector2u &size );
	void invalidateResources();

	static void resetGLState( int width, int height );
	static void resetGLBindings();

protected:
	void ensureResources();
	void destroyResources();

	FeVector2u m_size{ 0, 0 };
	float      m_projMatrix[16];

private:
	unsigned int m_vao{ 0 };
	unsigned int m_vbo{ 0 };
	size_t       m_vboCapacity{ 0 };
};

class FeRenderTexture : public FeRenderTarget
{
public:
	FeRenderTexture();
	~FeRenderTexture() override;

	bool create( unsigned int width, unsigned int height );
	void destroy();

	bool setActive( bool active = true ) override;
	void display();

	FeVector2u getSize() const override { return m_size; }
	const FeTexture &getTexture() const noexcept { return m_texture; }

	void setSmooth( bool smooth ) { m_texture.setSmooth( smooth ); }
	bool isSmooth() const noexcept { return m_texture.isSmooth(); }

	void setRepeated( bool repeated ) { m_texture.setRepeated( repeated ); }
	bool isRepeated() const noexcept { return m_texture.isRepeated(); }

	bool generateMipmap() { return m_texture.generateMipmap(); }

private:
	FeTexture    m_texture;
	unsigned int m_fbo{ 0 };
	bool         m_active{ false };
};

class FeRectangleShape : public FeDrawable, public FeTransformable
{
public:
	explicit FeRectangleShape( const FeVector2f &size = FeVector2f( 0.f, 0.f ) );

	void setSize( const FeVector2f &size );
	const FeVector2f &getSize() const noexcept { return m_size; }

	void setFillColor( const FeColor &color ) noexcept { m_fillColor = color; }
	const FeColor &getFillColor() const noexcept { return m_fillColor; }

	void setOutlineColor( const FeColor &color ) noexcept { m_outlineColor = color; }
	const FeColor &getOutlineColor() const noexcept { return m_outlineColor; }

	void setOutlineThickness( float thickness ) noexcept { m_outlineThickness = thickness; }
	float getOutlineThickness() const noexcept { return m_outlineThickness; }

	FeFloatRect getLocalBounds() const noexcept;
	FeFloatRect getGlobalBounds() const noexcept;

protected:
	void draw( FeRenderTarget &target, FeRenderStates states ) const override;

private:
	FeVector2f m_size{ 0.f, 0.f };
	FeColor    m_fillColor{ FeColor::White };
	FeColor    m_outlineColor{ FeColor::White };
	float      m_outlineThickness{ 0.f };
};

#endif // FE_GRAPHICS_HPP
