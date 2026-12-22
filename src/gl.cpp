#include "gl.h"
#include <vector>
#define X(T, N) T N;
GL_FUNCS(X)
#undef X

[[noreturn]] void fatal(const std::string& msg);

static void APIENTRY onDebug(GLenum, GLenum type, GLuint, GLenum severity, GLsizei, const GLchar* msg, const void*) {
    if (type == GL_DEBUG_TYPE_ERROR || severity == GL_DEBUG_SEVERITY_HIGH) fprintf(stderr, "GL: %s\n", msg);
}
bool glLoadAll() {
    bool ok = true;
#define X(T, N) N = (T)(void*)wglGetProcAddress(#N); if (!N) { fprintf(stderr, "missing %s\n", #N); ok = false; }
    GL_FUNCS(X)
#undef X
    if (ok) { glEnable(GL_DEBUG_OUTPUT); glDebugMessageCallback(onDebug, nullptr); }
    return ok;
}
static GLuint compile(const char* name, GLenum type, const std::string& src) {
    GLuint s = glCreateShader(type);
    const char* p = src.c_str();
    glShaderSource(s, 1, &p, nullptr); glCompileShader(s);
    GLint ok; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[4096]; glGetShaderInfoLog(s, sizeof log, nullptr, log); fatal(std::string("Shader ") + name + ":\n" + log); }
    return s;
}
GLuint buildProgram(const char* name, const std::string& vs, const std::string& fs) {
    GLuint p = glCreateProgram(), v = compile(name, GL_VERTEX_SHADER, vs);
    glAttachShader(p, v);
    GLuint f = 0;
    if (!fs.empty()) { f = compile(name, GL_FRAGMENT_SHADER, fs); glAttachShader(p, f); }
    glLinkProgram(p);
    GLint ok; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { char log[4096]; glGetProgramInfoLog(p, sizeof log, nullptr, log); fatal(std::string("Link ") + name + ":\n" + log); }
    glDeleteShader(v); if (f) glDeleteShader(f);
    return p;
}
