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

#include "fe_gl.hpp"
#include <SDL3/SDL_video.h>
#include <cstring>

namespace fe_gl
{
	PFNGLGENVERTEXARRAYSPROC        GenVertexArrays        = nullptr;
	PFNGLDELETEVERTEXARRAYSPROC     DeleteVertexArrays     = nullptr;
	PFNGLBINDVERTEXARRAYPROC        BindVertexArray        = nullptr;

	PFNGLGENBUFFERSPROC             GenBuffers             = nullptr;
	PFNGLDELETEBUFFERSPROC          DeleteBuffers          = nullptr;
	PFNGLBINDBUFFERPROC             BindBuffer             = nullptr;
	PFNGLBUFFERDATAPROC             BufferData             = nullptr;
	PFNGLBUFFERSUBDATAPROC          BufferSubData          = nullptr;

	PFNGLENABLEVERTEXATTRIBARRAYPROC  EnableVertexAttribArray  = nullptr;
	PFNGLDISABLEVERTEXATTRIBARRAYPROC DisableVertexAttribArray = nullptr;
	PFNGLVERTEXATTRIBPOINTERPROC      VertexAttribPointer      = nullptr;

	PFNGLCREATESHADERPROC           CreateShader           = nullptr;
	PFNGLDELETESHADERPROC           DeleteShader           = nullptr;
	PFNGLSHADERSOURCEPROC           ShaderSource           = nullptr;
	PFNGLCOMPILESHADERPROC          CompileShader          = nullptr;
	PFNGLGETSHADERIVPROC            GetShaderiv            = nullptr;
	PFNGLGETSHADERINFOLOGPROC       GetShaderInfoLog       = nullptr;

	PFNGLCREATEPROGRAMPROC          CreateProgram          = nullptr;
	PFNGLDELETEPROGRAMPROC          DeleteProgram          = nullptr;
	PFNGLATTACHSHADERPROC           AttachShader           = nullptr;
	PFNGLLINKPROGRAMPROC            LinkProgram            = nullptr;
	PFNGLGETPROGRAMIVPROC           GetProgramiv           = nullptr;
	PFNGLGETPROGRAMINFOLOGPROC      GetProgramInfoLog      = nullptr;
	PFNGLUSEPROGRAMPROC             UseProgram             = nullptr;

	PFNGLGETUNIFORMLOCATIONPROC     GetUniformLocation     = nullptr;
	PFNGLGETATTRIBLOCATIONPROC      GetAttribLocation      = nullptr;
	PFNGLBINDATTRIBLOCATIONPROC     BindAttribLocation     = nullptr;

	PFNGLUNIFORM1IPROC              Uniform1i              = nullptr;
	PFNGLUNIFORM1FPROC              Uniform1f              = nullptr;
	PFNGLUNIFORM2FPROC              Uniform2f              = nullptr;
	PFNGLUNIFORM3FPROC              Uniform3f              = nullptr;
	PFNGLUNIFORM4FPROC              Uniform4f              = nullptr;
	PFNGLUNIFORMMATRIX4FVPROC       UniformMatrix4fv       = nullptr;

	PFNGLACTIVETEXTUREPROC          ActiveTexture          = nullptr;
	PFNGLGENERATEMIPMAPPROC         GenerateMipmap         = nullptr;

	PFNGLBLENDFUNCSEPARATEPROC      BlendFuncSeparate      = nullptr;
	PFNGLBLENDEQUATIONSEPARATEPROC  BlendEquationSeparate  = nullptr;

	PFNGLGENFRAMEBUFFERSPROC        GenFramebuffers        = nullptr;
	PFNGLDELETEFRAMEBUFFERSPROC     DeleteFramebuffers     = nullptr;
	PFNGLBINDFRAMEBUFFERPROC        BindFramebuffer        = nullptr;
	PFNGLFRAMEBUFFERTEXTURE2DPROC   FramebufferTexture2D   = nullptr;
	PFNGLCHECKFRAMEBUFFERSTATUSPROC CheckFramebufferStatus = nullptr;

	namespace
	{
		bool g_initialized = false;
		bool g_core_profile = false;
		bool g_has_fbo = false;
		bool g_has_shaders = false;

		template <typename T>
		bool load_proc( T &fn, const char *name )
		{
			fn = reinterpret_cast<T>( SDL_GL_GetProcAddress( name ) );
			return fn != nullptr;
		}
	}

	bool init()
	{
		if ( g_initialized )
			return true;

		if ( !SDL_GL_GetCurrentContext() )
			return false;

		bool ok = true;

		// VAO / VBO / Vertex Attribs
		ok &= load_proc( GenVertexArrays, "glGenVertexArrays" );
		ok &= load_proc( DeleteVertexArrays, "glDeleteVertexArrays" );
		ok &= load_proc( BindVertexArray, "glBindVertexArray" );

		ok &= load_proc( GenBuffers, "glGenBuffers" );
		ok &= load_proc( DeleteBuffers, "glDeleteBuffers" );
		ok &= load_proc( BindBuffer, "glBindBuffer" );
		ok &= load_proc( BufferData, "glBufferData" );
		ok &= load_proc( BufferSubData, "glBufferSubData" );

		ok &= load_proc( EnableVertexAttribArray, "glEnableVertexAttribArray" );
		ok &= load_proc( DisableVertexAttribArray, "glDisableVertexAttribArray" );
		ok &= load_proc( VertexAttribPointer, "glVertexAttribPointer" );

		// Shaders & Programs
		bool shaders_ok = true;
		shaders_ok &= load_proc( CreateShader, "glCreateShader" );
		shaders_ok &= load_proc( DeleteShader, "glDeleteShader" );
		shaders_ok &= load_proc( ShaderSource, "glShaderSource" );
		shaders_ok &= load_proc( CompileShader, "glCompileShader" );
		shaders_ok &= load_proc( GetShaderiv, "glGetShaderiv" );
		shaders_ok &= load_proc( GetShaderInfoLog, "glGetShaderInfoLog" );

		shaders_ok &= load_proc( CreateProgram, "glCreateProgram" );
		shaders_ok &= load_proc( DeleteProgram, "glDeleteProgram" );
		shaders_ok &= load_proc( AttachShader, "glAttachShader" );
		shaders_ok &= load_proc( LinkProgram, "glLinkProgram" );
		shaders_ok &= load_proc( GetProgramiv, "glGetProgramiv" );
		shaders_ok &= load_proc( GetProgramInfoLog, "glGetProgramInfoLog" );
		shaders_ok &= load_proc( UseProgram, "glUseProgram" );

		shaders_ok &= load_proc( GetUniformLocation, "glGetUniformLocation" );
		shaders_ok &= load_proc( GetAttribLocation, "glGetAttribLocation" );
		shaders_ok &= load_proc( BindAttribLocation, "glBindAttribLocation" );

		shaders_ok &= load_proc( Uniform1i, "glUniform1i" );
		shaders_ok &= load_proc( Uniform1f, "glUniform1f" );
		shaders_ok &= load_proc( Uniform2f, "glUniform2f" );
		shaders_ok &= load_proc( Uniform3f, "glUniform3f" );
		shaders_ok &= load_proc( Uniform4f, "glUniform4f" );
		shaders_ok &= load_proc( UniformMatrix4fv, "glUniformMatrix4fv" );
		g_has_shaders = shaders_ok;
		ok &= shaders_ok;

		// Textures
		ok &= load_proc( ActiveTexture, "glActiveTexture" );
		ok &= load_proc( GenerateMipmap, "glGenerateMipmap" );

		// Blending
		ok &= load_proc( BlendFuncSeparate, "glBlendFuncSeparate" );
		ok &= load_proc( BlendEquationSeparate, "glBlendEquationSeparate" );

		// Framebuffers
		bool fbo_ok = true;
		fbo_ok &= load_proc( GenFramebuffers, "glGenFramebuffers" );
		fbo_ok &= load_proc( DeleteFramebuffers, "glDeleteFramebuffers" );
		fbo_ok &= load_proc( BindFramebuffer, "glBindFramebuffer" );
		fbo_ok &= load_proc( FramebufferTexture2D, "glFramebufferTexture2D" );
		fbo_ok &= load_proc( CheckFramebufferStatus, "glCheckFramebufferStatus" );
		g_has_fbo = fbo_ok;
		ok &= fbo_ok;

		// Detect Core vs Compatibility profile
		GLint profile_mask = 0;
		glGetIntegerv( GL_CONTEXT_PROFILE_MASK, &profile_mask );
		if ( glGetError() == GL_NO_ERROR )
			g_core_profile = ( profile_mask & GL_CONTEXT_CORE_PROFILE_BIT ) != 0;
		else
			g_core_profile = false;

		g_initialized = ok;
		return ok;
	}

	void reset()
	{
		g_initialized = false;
		g_core_profile = false;
		g_has_fbo = false;
		g_has_shaders = false;

		GenVertexArrays = nullptr;
		DeleteVertexArrays = nullptr;
		BindVertexArray = nullptr;
		GenBuffers = nullptr;
		DeleteBuffers = nullptr;
		BindBuffer = nullptr;
		BufferData = nullptr;
		BufferSubData = nullptr;
		EnableVertexAttribArray = nullptr;
		DisableVertexAttribArray = nullptr;
		VertexAttribPointer = nullptr;
		CreateShader = nullptr;
		DeleteShader = nullptr;
		ShaderSource = nullptr;
		CompileShader = nullptr;
		GetShaderiv = nullptr;
		GetShaderInfoLog = nullptr;
		CreateProgram = nullptr;
		DeleteProgram = nullptr;
		AttachShader = nullptr;
		LinkProgram = nullptr;
		GetProgramiv = nullptr;
		GetProgramInfoLog = nullptr;
		UseProgram = nullptr;
		GetUniformLocation = nullptr;
		GetAttribLocation = nullptr;
		BindAttribLocation = nullptr;
		Uniform1i = nullptr;
		Uniform1f = nullptr;
		Uniform2f = nullptr;
		Uniform3f = nullptr;
		Uniform4f = nullptr;
		UniformMatrix4fv = nullptr;
		ActiveTexture = nullptr;
		GenerateMipmap = nullptr;
		BlendFuncSeparate = nullptr;
		BlendEquationSeparate = nullptr;
		GenFramebuffers = nullptr;
		DeleteFramebuffers = nullptr;
		BindFramebuffer = nullptr;
		FramebufferTexture2D = nullptr;
		CheckFramebufferStatus = nullptr;
	}

	bool is_initialized()
	{
		return g_initialized;
	}

	bool is_core_profile()
	{
		return g_core_profile;
	}

	bool has_fbo()
	{
		return g_has_fbo;
	}

	bool has_shaders()
	{
		return g_has_shaders;
	}
}
