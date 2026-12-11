/*
 *
 *  Attract-Mode frontend
 *  Copyright (C) 2014-2026 Andrew Mickelson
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

#include "fe_shader.hpp"
#include "fe_presentable.hpp"
#include "fe_image.hpp"
#include "fe_present.hpp"
#include <type_traits>

FeShader::FeShader()
	: m_type( Empty )
{
}

bool FeShader::load( FeInputStream &vert_shader,
		FeInputStream &frag_shader )
{
	// silently fail if shaders aren't available
	if ( !FeShaderProgram::isAvailable() )
		return true;

	m_type = VertexAndFragment;
	return m_shader.loadFromStream( vert_shader, frag_shader );
}

bool FeShader::load( FeInputStream &sh,
		Type t )
{
	// silently fail if shaders aren't available
	if ( !FeShaderProgram::isAvailable() || ( t == Empty ) )
		return true;

	m_type = t;
	return m_shader.loadFromStream( sh,
		( t == Fragment ) ? FeShaderProgram::Fragment : FeShaderProgram::Vertex );
}

bool FeShader::load( const std::string &vert_shader,
		const std::string &frag_shader )
{
	// silently fail if shaders aren't available
	if ( !FeShaderProgram::isAvailable() )
		return true;

	m_type = VertexAndFragment;
	return m_shader.loadFromFile( vert_shader, frag_shader );
}

bool FeShader::load( const std::string &sh,
		Type t )
{
	// silently fail if shaders aren't available
	if ( !FeShaderProgram::isAvailable() || ( t == Empty ) )
		return true;

	m_type = t;
	return m_shader.loadFromFile( sh,
		( t == Fragment ) ? FeShaderProgram::Fragment : FeShaderProgram::Vertex );
}

void FeShader::set_param( const char *name, float x )
{
	if ( m_type != Empty )
	{
		m_shader.setUniform( name, x );
		FePresent::script_flag_redraw();
	}
}

void FeShader::set_param( const char *name, float x, float y )
{
	if ( m_type != Empty )
	{
		m_shader.setUniform( name, FeVector2f( x, y ) );
		FePresent::script_flag_redraw();
	}
}

void FeShader::set_param( const char *name, float x, float y, float z )
{
	if ( m_type != Empty )
	{
		m_shader.setUniform( name, FeVector3f( x, y, z ) );
		FePresent::script_flag_redraw();
	}
}

void FeShader::set_param( const char *name, float x, float y, float z, float w )
{
	if ( m_type != Empty )
	{
		m_shader.setUniform( name, x, y, z, w );
		FePresent::script_flag_redraw();
	}
}

void FeShader::set_texture_param( const char *name )
{
	if ( m_type != Empty )
	{
		m_shader.setUniform( name, FeShaderProgram::CurrentTexture );
		FePresent::script_flag_redraw();
	}
}

namespace
{
	template <typename T>
	void set_texture_uniform_impl( FeShaderProgram &shader, const char *name, const T *texture )
	{
		if constexpr ( std::is_same_v<T, FeTexture> )
		{
			if ( texture )
			{
				shader.setUniform( name, *texture );
				FePresent::script_flag_redraw();
			}
		}
		else
		{
			(void)shader;
			(void)name;
			(void)texture;
		}
	}
}

void FeShader::set_texture_param( const char *name, FeImage *image )
{
	if ( ( m_type != Empty ) && ( image ) )
	{
		set_texture_uniform_impl( m_shader, name, image->get_texture() );
	}
}
