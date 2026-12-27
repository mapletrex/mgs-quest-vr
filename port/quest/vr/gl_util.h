#pragma once
#include <GLES3/gl32.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unordered_map>
void vrLog(const char *fmt, ...);
inline GLuint compileStage(GLenum type, const std::string &body, const char *extension = "", bool mayFail = false) {
    std::string src = std::string("#version 320 es\n") + extension + "precision highp float; precision highp int; precision highp sampler2D; precision highp sampler2DArray;\n" + body;
    const char *p = src.c_str(); GLuint s = glCreateShader(type); glShaderSource(s, 1, &p, nullptr); glCompileShader(s);
    GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[2000]; glGetShaderInfoLog(s, sizeof log, nullptr, log); vrLog("shader error: %s", log); if (!mayFail) abort(); glDeleteShader(s); return 0; }
    return s; }
inline GLuint makeProgram(const std::string &vs, const std::string &fs, const char *extension = "", bool mayFail = false) {
    GLuint b = compileStage(GL_FRAGMENT_SHADER, fs, extension, mayFail); if (!b) return 0;
    GLuint p = glCreateProgram(), a = compileStage(GL_VERTEX_SHADER, vs);
    glAttachShader(p, a); glAttachShader(p, b); glLinkProgram(p); glDeleteShader(a); glDeleteShader(b);
    GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { char log[2000]; glGetProgramInfoLog(p, sizeof log, nullptr, log); vrLog("link error: %s", log); if (!mayFail) abort(); glDeleteProgram(p); return 0; }
    return p; }
inline GLuint makeTexture(int w, int h, GLenum fmt, GLenum filter) {
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glTexStorage2D(GL_TEXTURE_2D, 1, fmt, w, h);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); return t; }
inline GLuint makeTarget(GLuint tex) { GLuint f; glGenFramebuffers(1, &f); glBindFramebuffer(GL_FRAMEBUFFER, f); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0); return f; }
/* Uniform locations, looked up once per program (each GL thread keeps its own list). */
inline GLint uloc(GLuint prog, const char *name) {
    static thread_local std::unordered_map<uint64_t, GLint> seen; uint64_t key = (uint64_t)prog << 48 ^ (uint64_t)(uintptr_t)name; auto it = seen.find(key);
    return it != seen.end() ? it->second : seen[key] = glGetUniformLocation(prog, name); }
