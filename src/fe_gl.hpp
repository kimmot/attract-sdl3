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

#ifndef FE_GL_HPP
#define FE_GL_HPP

#include <SDL3/SDL_opengl.h>

// OpenGL 3.3 entry points loaded dynamically via SDL_GL_GetProcAddress.
// Using fe_gl:: namespace avoids any symbol collision with system headers.
namespace fe_gl
{
	bool init();
	void reset();
	bool is_initialized();
	bool is_core_profile();
	bool has_fbo();
	bool has_shaders();

	// VAO / VBO / Vertex Attribs
	extern PFNGLGENVERTEXARRAYSPROC        GenVertexArrays;
	extern PFNGLDELETEVERTEXARRAYSPROC     DeleteVertexArrays;
	extern PFNGLBINDVERTEXARRAYPROC        BindVertexArray;

	extern PFNGLGENBUFFERSPROC             GenBuffers;
	extern PFNGLDELETEBUFFERSPROC          DeleteBuffers;
	extern PFNGLBINDBUFFERPROC             BindBuffer;
	extern PFNGLBUFFERDATAPROC             BufferData;
	extern PFNGLBUFFERSUBDATAPROC          BufferSubData;

	extern PFNGLENABLEVERTEXATTRIBARRAYPROC  EnableVertexAttribArray;
	extern PFNGLDISABLEVERTEXATTRIBARRAYPROC DisableVertexAttribArray;
	extern PFNGLVERTEXATTRIBPOINTERPROC      VertexAttribPointer;

	// Shaders & Programs
	extern PFNGLCREATESHADERPROC           CreateShader;
	extern PFNGLDELETESHADERPROC           DeleteShader;
	extern PFNGLSHADERSOURCEPROC           ShaderSource;
	extern PFNGLCOMPILESHADERPROC          CompileShader;
	extern PFNGLGETSHADERIVPROC            GetShaderiv;
	extern PFNGLGETSHADERINFOLOGPROC       GetShaderInfoLog;

	extern PFNGLCREATEPROGRAMPROC          CreateProgram;
	extern PFNGLDELETEPROGRAMPROC          DeleteProgram;
	extern PFNGLATTACHSHADERPROC           AttachShader;
	extern PFNGLLINKPROGRAMPROC            LinkProgram;
	extern PFNGLGETPROGRAMIVPROC           GetProgramiv;
	extern PFNGLGETPROGRAMINFOLOGPROC      GetProgramInfoLog;
	extern PFNGLUSEPROGRAMPROC             UseProgram;

	extern PFNGLGETUNIFORMLOCATIONPROC     GetUniformLocation;
	extern PFNGLGETATTRIBLOCATIONPROC      GetAttribLocation;
	extern PFNGLBINDATTRIBLOCATIONPROC     BindAttribLocation;

	extern PFNGLUNIFORM1IPROC              Uniform1i;
	extern PFNGLUNIFORM1FPROC              Uniform1f;
	extern PFNGLUNIFORM2FPROC              Uniform2f;
	extern PFNGLUNIFORM3FPROC              Uniform3f;
	extern PFNGLUNIFORM4FPROC              Uniform4f;
	extern PFNGLUNIFORMMATRIX4FVPROC       UniformMatrix4fv;

	// Textures
	extern PFNGLACTIVETEXTUREPROC          ActiveTexture;
	extern PFNGLGENERATEMIPMAPPROC         GenerateMipmap;

	// Blending
	extern PFNGLBLENDFUNCSEPARATEPROC      BlendFuncSeparate;
	extern PFNGLBLENDEQUATIONSEPARATEPROC  BlendEquationSeparate;

	// Framebuffers
	extern PFNGLGENFRAMEBUFFERSPROC        GenFramebuffers;
	extern PFNGLDELETEFRAMEBUFFERSPROC     DeleteFramebuffers;
	extern PFNGLBINDFRAMEBUFFERPROC        BindFramebuffer;
	extern PFNGLFRAMEBUFFERTEXTURE2DPROC   FramebufferTexture2D;
	extern PFNGLCHECKFRAMEBUFFERSTATUSPROC CheckFramebufferStatus;
}

#endif // FE_GL_HPP
