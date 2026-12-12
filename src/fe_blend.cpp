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

#include "fe_blend.hpp"

namespace
{
	const char *DEFAULT_SHADER_GLSL_MULTIPLIED =
		"uniform sampler2D fe_uTexture;\n"
		"void main(){\n"
		"vec4 pixel = texture2D(fe_uTexture, gl_TexCoord[0].xy);\n"
		"gl_FragColor = gl_Color * pixel;\n"
		"gl_FragColor.xyz *= gl_FragColor.w;}\n";

	const char *DEFAULT_SHADER_GLSL_OVERLAY =
		"uniform sampler2D fe_uTexture;\n"
		"void main(){\n"
		"vec4 pixel = texture2D(fe_uTexture, gl_TexCoord[0].xy);\n"
		"gl_FragColor = gl_Color * pixel;\n"
		"gl_FragColor = mix(vec4(0.5,0.5,0.5,1.0), gl_FragColor, gl_FragColor.w);}\n";

	const char *DEFAULT_SHADER_GLSL_PREMULTIPLIED =
		"uniform sampler2D fe_uTexture;\n"
		"void main(){\n"
		"vec4 pixel = texture2D(fe_uTexture, gl_TexCoord[0].xy);\n"
		"gl_FragColor = gl_Color * pixel;\n"
		"gl_FragColor.xyz *= gl_Color.w * sign(pixel.w);}\n";

	FeShaderProgram *default_shader_multiplied = nullptr;
	FeShaderProgram *default_shader_overlay = nullptr;
	FeShaderProgram *default_shader_premultiplied = nullptr;
}

FeBlendMode FeBlend::get_blend_mode( int blend_mode )
{
	switch ( blend_mode )
	{
		case FeBlend::Add:
			return FeBlendAdd;

		case FeBlend::Subtract:
			return FeBlendMode(
				FeBlendMode::SrcAlpha, FeBlendMode::One, FeBlendMode::ReverseSubtract,
				FeBlendMode::One, FeBlendMode::One, FeBlendMode::ReverseSubtract );

		case FeBlend::Screen:
			return FeBlendMode( FeBlendMode::One, FeBlendMode::OneMinusSrcColor );

		case FeBlend::Multiply:
			return FeBlendMode( FeBlendMode::DstColor, FeBlendMode::OneMinusSrcAlpha );

		case FeBlend::Overlay:
			return FeBlendMode( FeBlendMode::DstColor, FeBlendMode::SrcColor );

		case FeBlend::Premultiplied:
			return FeBlendMode( FeBlendMode::One, FeBlendMode::OneMinusSrcAlpha );

		case FeBlend::None:
			return FeBlendNone;

		case FeBlend::Alpha:
		default:
			return FeBlendAlpha;
	}
}

FeShaderProgram *FeBlend::get_default_shader( int blend_mode )
{
	if ( !FeShaderProgram::isAvailable() )
		return nullptr;

	switch ( blend_mode )
	{
		case FeBlend::Alpha:
		case FeBlend::Add:
		case FeBlend::Subtract:
		case FeBlend::None:
			return nullptr;

		case FeBlend::Screen:
		case FeBlend::Multiply:
			if ( !default_shader_multiplied )
			{
				default_shader_multiplied = new FeShaderProgram();
				if ( !default_shader_multiplied->loadFromMemory(
					DEFAULT_SHADER_GLSL_MULTIPLIED, FeShaderProgram::Fragment ) )
				{
					delete default_shader_multiplied;
					default_shader_multiplied = nullptr;
				}
			}
			return default_shader_multiplied;

		case FeBlend::Overlay:
			if ( !default_shader_overlay )
			{
				default_shader_overlay = new FeShaderProgram();
				if ( !default_shader_overlay->loadFromMemory(
					DEFAULT_SHADER_GLSL_OVERLAY, FeShaderProgram::Fragment ) )
				{
					delete default_shader_overlay;
					default_shader_overlay = nullptr;
				}
			}
			return default_shader_overlay;

		case FeBlend::Premultiplied:
			if ( !default_shader_premultiplied )
			{
				default_shader_premultiplied = new FeShaderProgram();
				if ( !default_shader_premultiplied->loadFromMemory(
					DEFAULT_SHADER_GLSL_PREMULTIPLIED, FeShaderProgram::Fragment ) )
				{
					delete default_shader_premultiplied;
					default_shader_premultiplied = nullptr;
				}
			}
			return default_shader_premultiplied;

		default:
			return nullptr;
	}
}

void FeBlend::clear_default_shaders()
{
	delete default_shader_multiplied;
	default_shader_multiplied = nullptr;

	delete default_shader_overlay;
	default_shader_overlay = nullptr;

	delete default_shader_premultiplied;
	default_shader_premultiplied = nullptr;
}
