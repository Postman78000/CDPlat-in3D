#pragma once

// Fonctions OpenGL ES 2.0 chargées à l'exécution (SDL_GL_GetProcAddress).
// Aucun lien avec libEGL ni libGLESv2 : le même binaire fonctionne avec Mesa,
// ANGLE et le pilote propriétaire de l'Orange Pi 4 Pro (règle 0.4). Les types
// viennent des en-têtes Khronos ; le chargeur tient en quelques lignes et
// remplace le générateur glad.

#ifndef GL_GLES_PROTOTYPES
#define GL_GLES_PROTOTYPES 0
#endif
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>

#include <string>

#define CDP_GL_FUNCTIONS(X)                                    \
    X(PFNGLACTIVETEXTUREPROC, ActiveTexture)                   \
    X(PFNGLATTACHSHADERPROC, AttachShader)                     \
    X(PFNGLBINDATTRIBLOCATIONPROC, BindAttribLocation)         \
    X(PFNGLBINDBUFFERPROC, BindBuffer)                         \
    X(PFNGLBINDFRAMEBUFFERPROC, BindFramebuffer)               \
    X(PFNGLBINDTEXTUREPROC, BindTexture)                       \
    X(PFNGLBLENDFUNCPROC, BlendFunc)                           \
    X(PFNGLBUFFERDATAPROC, BufferData)                         \
    X(PFNGLCLEARPROC, Clear)                                   \
    X(PFNGLCLEARCOLORPROC, ClearColor)                         \
    X(PFNGLCOMPILESHADERPROC, CompileShader)                   \
    X(PFNGLCREATEPROGRAMPROC, CreateProgram)                   \
    X(PFNGLCREATESHADERPROC, CreateShader)                     \
    X(PFNGLCULLFACEPROC, CullFace)                             \
    X(PFNGLDELETEBUFFERSPROC, DeleteBuffers)                   \
    X(PFNGLDELETEPROGRAMPROC, DeleteProgram)                   \
    X(PFNGLDELETESHADERPROC, DeleteShader)                     \
    X(PFNGLDELETETEXTURESPROC, DeleteTextures)                 \
    X(PFNGLDEPTHFUNCPROC, DepthFunc)                           \
    X(PFNGLDEPTHMASKPROC, DepthMask)                           \
    X(PFNGLDISABLEPROC, Disable)                               \
    X(PFNGLDISABLEVERTEXATTRIBARRAYPROC, DisableVertexAttribArray) \
    X(PFNGLDRAWELEMENTSPROC, DrawElements)                     \
    X(PFNGLENABLEPROC, Enable)                                 \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, EnableVertexAttribArray) \
    X(PFNGLFINISHPROC, Finish)                                 \
    X(PFNGLGENBUFFERSPROC, GenBuffers)                         \
    X(PFNGLGENERATEMIPMAPPROC, GenerateMipmap)                 \
    X(PFNGLGENTEXTURESPROC, GenTextures)                       \
    X(PFNGLGETERRORPROC, GetError)                             \
    X(PFNGLGETFLOATVPROC, GetFloatv)                           \
    X(PFNGLGETINTEGERVPROC, GetIntegerv)                       \
    X(PFNGLGETPROGRAMINFOLOGPROC, GetProgramInfoLog)           \
    X(PFNGLGETPROGRAMIVPROC, GetProgramiv)                     \
    X(PFNGLGETSHADERINFOLOGPROC, GetShaderInfoLog)             \
    X(PFNGLGETSHADERIVPROC, GetShaderiv)                       \
    X(PFNGLGETSTRINGPROC, GetString)                           \
    X(PFNGLGETUNIFORMLOCATIONPROC, GetUniformLocation)         \
    X(PFNGLLINKPROGRAMPROC, LinkProgram)                       \
    X(PFNGLPIXELSTOREIPROC, PixelStorei)                       \
    X(PFNGLREADPIXELSPROC, ReadPixels)                         \
    X(PFNGLSHADERSOURCEPROC, ShaderSource)                     \
    X(PFNGLTEXIMAGE2DPROC, TexImage2D)                         \
    X(PFNGLTEXPARAMETERFPROC, TexParameterf)                   \
    X(PFNGLTEXPARAMETERIPROC, TexParameteri)                   \
    X(PFNGLUNIFORM1FPROC, Uniform1f)                           \
    X(PFNGLUNIFORM1FVPROC, Uniform1fv)                         \
    X(PFNGLUNIFORM1IPROC, Uniform1i)                           \
    X(PFNGLUNIFORM2FPROC, Uniform2f)                           \
    X(PFNGLUNIFORM3FPROC, Uniform3f)                           \
    X(PFNGLUNIFORM4FPROC, Uniform4f)                           \
    X(PFNGLUNIFORMMATRIX4FVPROC, UniformMatrix4fv)             \
    X(PFNGLUSEPROGRAMPROC, UseProgram)                         \
    X(PFNGLVERTEXATTRIBPOINTERPROC, VertexAttribPointer)       \
    X(PFNGLVIEWPORTPROC, Viewport)

namespace cdp3d {

struct GlFunctions {
#define CDP_GL_MEMBER(type, name) type name{nullptr};
    CDP_GL_FUNCTIONS(CDP_GL_MEMBER)
#undef CDP_GL_MEMBER
};

extern GlFunctions gl;

using GlResolver = void* (*)(const char* name);

// Charge toutes les fonctions ; un contexte doit être courant.
// `missing` reçoit le nom de la première fonction absente.
bool loadGl(GlResolver resolver, std::string& missing);

} // namespace cdp3d
