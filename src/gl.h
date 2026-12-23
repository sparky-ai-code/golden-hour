// Hand-rolled OpenGL 4.5 loader: only the entry points the renderer uses.
#pragma once
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <GL/gl.h>
#include <GL/glext.h>
#include <string>

#define GL_FUNCS(X) \
 X(PFNGLGETNAMEDBUFFERSUBDATAPROC,glGetNamedBufferSubData) X(PFNGLMEMORYBARRIERPROC,glMemoryBarrier) \
 X(PFNGLCREATESHADERPROC,glCreateShader) X(PFNGLSHADERSOURCEPROC,glShaderSource) X(PFNGLCOMPILESHADERPROC,glCompileShader) \
 X(PFNGLGETSHADERIVPROC,glGetShaderiv) X(PFNGLGETSHADERINFOLOGPROC,glGetShaderInfoLog) X(PFNGLCREATEPROGRAMPROC,glCreateProgram) \
 X(PFNGLATTACHSHADERPROC,glAttachShader) X(PFNGLLINKPROGRAMPROC,glLinkProgram) X(PFNGLGETPROGRAMIVPROC,glGetProgramiv) \
 X(PFNGLGETPROGRAMINFOLOGPROC,glGetProgramInfoLog) X(PFNGLUSEPROGRAMPROC,glUseProgram) X(PFNGLDELETESHADERPROC,glDeleteShader) \
 X(PFNGLGETUNIFORMLOCATIONPROC,glGetUniformLocation) X(PFNGLUNIFORM1IPROC,glUniform1i) X(PFNGLUNIFORM1FPROC,glUniform1f) \
 X(PFNGLUNIFORM2FPROC,glUniform2f) X(PFNGLUNIFORM3FPROC,glUniform3f) X(PFNGLUNIFORM4FPROC,glUniform4f) \
 X(PFNGLUNIFORM4FVPROC,glUniform4fv) X(PFNGLUNIFORMMATRIX4FVPROC,glUniformMatrix4fv) \
 X(PFNGLCREATEBUFFERSPROC,glCreateBuffers) X(PFNGLNAMEDBUFFERDATAPROC,glNamedBufferData) \
 X(PFNGLNAMEDBUFFERSUBDATAPROC,glNamedBufferSubData) X(PFNGLBINDBUFFERBASEPROC,glBindBufferBase) \
 X(PFNGLCREATEVERTEXARRAYSPROC,glCreateVertexArrays) X(PFNGLBINDVERTEXARRAYPROC,glBindVertexArray) \
 X(PFNGLVERTEXARRAYVERTEXBUFFERPROC,glVertexArrayVertexBuffer) X(PFNGLVERTEXARRAYELEMENTBUFFERPROC,glVertexArrayElementBuffer) \
 X(PFNGLENABLEVERTEXARRAYATTRIBPROC,glEnableVertexArrayAttrib) X(PFNGLVERTEXARRAYATTRIBFORMATPROC,glVertexArrayAttribFormat) \
 X(PFNGLVERTEXARRAYATTRIBBINDINGPROC,glVertexArrayAttribBinding) \
 X(PFNGLCREATETEXTURESPROC,glCreateTextures) X(PFNGLTEXTURESTORAGE2DPROC,glTextureStorage2D) X(PFNGLTEXTURESTORAGE3DPROC,glTextureStorage3D) \
 X(PFNGLTEXTURESUBIMAGE2DPROC,glTextureSubImage2D) X(PFNGLTEXTURESUBIMAGE3DPROC,glTextureSubImage3D) X(PFNGLTEXTUREPARAMETERIPROC,glTextureParameteri) \
 X(PFNGLTEXTUREPARAMETERFPROC,glTextureParameterf) X(PFNGLTEXTUREPARAMETERFVPROC,glTextureParameterfv) X(PFNGLGENERATETEXTUREMIPMAPPROC,glGenerateTextureMipmap) X(PFNGLBINDTEXTUREUNITPROC,glBindTextureUnit) \
 X(PFNGLCREATEFRAMEBUFFERSPROC,glCreateFramebuffers) X(PFNGLNAMEDFRAMEBUFFERTEXTUREPROC,glNamedFramebufferTexture) \
 X(PFNGLNAMEDFRAMEBUFFERTEXTURELAYERPROC,glNamedFramebufferTextureLayer) X(PFNGLNAMEDFRAMEBUFFERDRAWBUFFERSPROC,glNamedFramebufferDrawBuffers) \
 X(PFNGLBINDFRAMEBUFFERPROC,glBindFramebuffer) X(PFNGLCHECKNAMEDFRAMEBUFFERSTATUSPROC,glCheckNamedFramebufferStatus) \
 X(PFNGLDELETEVERTEXARRAYSPROC,glDeleteVertexArrays) X(PFNGLDELETEBUFFERSPROC,glDeleteBuffers) X(PFNGLDELETEFRAMEBUFFERSPROC,glDeleteFramebuffers) X(PFNGLCLEARNAMEDFRAMEBUFFERFVPROC,glClearNamedFramebufferfv) \
 X(PFNGLCLIPCONTROLPROC,glClipControl) X(PFNGLDRAWELEMENTSINSTANCEDPROC,glDrawElementsInstanced) X(PFNGLDRAWARRAYSINSTANCEDPROC,glDrawArraysInstanced) \
 X(PFNGLTEXTUREBUFFERPROC,glTextureBuffer) X(PFNGLDEBUGMESSAGECALLBACKPROC,glDebugMessageCallback) \
 X(PFNGLBLITNAMEDFRAMEBUFFERPROC,glBlitNamedFramebuffer) X(PFNGLBLENDFUNCSEPARATEPROC,glBlendFuncSeparate) \
 X(PFNGLGENQUERIESPROC,glGenQueries) X(PFNGLQUERYCOUNTERPROC,glQueryCounter) X(PFNGLGETQUERYOBJECTUI64VPROC,glGetQueryObjectui64v)
#define X(T, N) extern T N;
GL_FUNCS(X)
#undef X

bool glLoadAll();                       // needs a current context
GLuint buildProgram(const char* name, const std::string& vs, const std::string& fs);
struct Prog {
    GLuint id = 0;
    GLint loc(const char* n) const { return glGetUniformLocation(id, n); }
    void use() const { glUseProgram(id); }
    void i(const char* n, int v) const { glUniform1i(loc(n), v); }
    void f(const char* n, float v) const { glUniform1f(loc(n), v); }
    void f2(const char* n, float a, float b) const { glUniform2f(loc(n), a, b); }
    void f3(const char* n, float a, float b, float c) const { glUniform3f(loc(n), a, b, c); }
    void f4(const char* n, float a, float b, float c, float d) const { glUniform4f(loc(n), a, b, c, d); }
    void m(const char* n, const float* v, int count = 1) const { glUniformMatrix4fv(loc(n), count, 0, v); }
};
