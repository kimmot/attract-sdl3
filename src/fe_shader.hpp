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

#ifndef FE_SHADER_HPP
#define FE_SHADER_HPP

#include "fe_graphics.hpp"
#include "fe_file.hpp"

class FeImage;

class FeShader
{
public:
	enum Type
	{
		Empty,
		VertexAndFragment,
		Vertex,
		Fragment
	};

	FeShader();
	bool load( FeInputStream &vert, FeInputStream &frag );
	bool load( FeInputStream &sh, Type t );

	bool load( const std::string &vert, const std::string &frag );
	bool load( const std::string &sh, Type t );

	void set_param( const char *name, float x );
	void set_param( const char *name, float x, float y );
	void set_param( const char *name, float x, float y, float z );
	void set_param( const char *name, float x, float y, float z, float w );
	void set_texture_param( const char *name );
	void set_texture_param( const char *name, FeImage *image );

	const FeShaderProgram *get_shader() const { return ( m_type != Empty ) ? &m_shader : nullptr; };
	Type get_type() const { return m_type; };

private:
	FeShader( const FeShader & );
	const FeShader &operator=( const FeShader & );

	Type m_type;
	FeShaderProgram m_shader;
};

#endif
