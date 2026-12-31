// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <string>

#ifdef _WIN32
#define REVCS_COMPAT_GL_API APIENTRY
#else
#define REVCS_COMPAT_GL_API
#endif

struct CCompatGlFunctions {
    using CreateShader = GLuint (REVCS_COMPAT_GL_API*)(GLenum);
    using ShaderSource = void (REVCS_COMPAT_GL_API*)(GLuint, GLsizei, const char* const*, const GLint*);
    using CompileShader = void (REVCS_COMPAT_GL_API*)(GLuint);
    using GetShader = void (REVCS_COMPAT_GL_API*)(GLuint, GLenum, GLint*);
    using InfoLog = void (REVCS_COMPAT_GL_API*)(GLuint, GLsizei, GLsizei*, char*);
    using DeleteShader = void (REVCS_COMPAT_GL_API*)(GLuint);
    using CreateProgram = GLuint (REVCS_COMPAT_GL_API*)();
    using AttachShader = void (REVCS_COMPAT_GL_API*)(GLuint, GLuint);
    using LinkProgram = void (REVCS_COMPAT_GL_API*)(GLuint);
    using GetProgram = void (REVCS_COMPAT_GL_API*)(GLuint, GLenum, GLint*);
    using DeleteProgram = void (REVCS_COMPAT_GL_API*)(GLuint);
    using UseProgram = void (REVCS_COMPAT_GL_API*)(GLuint);
    using GetUniform = GLint (REVCS_COMPAT_GL_API*)(GLuint, const char*);
    using UniformInteger = void (REVCS_COMPAT_GL_API*)(GLint, GLint);

    using ActiveTexture = void (REVCS_COMPAT_GL_API*)(GLenum);
    ActiveTexture activeTexture = nullptr;
    using Uniform3 = void (REVCS_COMPAT_GL_API*)(GLint, GLfloat, GLfloat, GLfloat);
    Uniform3 uniform3 = nullptr;
    CreateShader createShader = nullptr;
    ShaderSource shaderSource = nullptr;
    CompileShader compileShader = nullptr;
    GetShader getShader = nullptr;
    InfoLog shaderInfoLog = nullptr;
    InfoLog programInfoLog = nullptr;
    DeleteShader deleteShader = nullptr;
    CreateProgram createProgram = nullptr;
    AttachShader attachShader = nullptr;
    LinkProgram linkProgram = nullptr;
    GetProgram getProgram = nullptr;
    DeleteProgram deleteProgram = nullptr;
    UseProgram useProgram = nullptr;
    GetUniform getUniform = nullptr;
    UniformInteger uniformInteger = nullptr;

    bool valid() const {
        return createShader && shaderSource && compileShader && getShader && deleteShader &&
            createProgram && attachShader && linkProgram && getProgram && deleteProgram &&
            useProgram && getUniform && uniformInteger;
    }
};

inline CCompatGlFunctions CompatGlFunctions() {
    CCompatGlFunctions functions;
#ifdef _WIN32
    const auto address = [](const char* name) {
        const PROC result = wglGetProcAddress(name);
        const auto value = reinterpret_cast<uintptr_t>(result);
        return value > 3 && value != uintptr_t(-1) ? result : nullptr;
    };
    functions.activeTexture = reinterpret_cast<CCompatGlFunctions::ActiveTexture>(address("glActiveTexture"));
    functions.uniform3 = reinterpret_cast<CCompatGlFunctions::Uniform3>(address("glUniform3f"));
    functions.createShader = reinterpret_cast<CCompatGlFunctions::CreateShader>(address("glCreateShader"));
    functions.shaderSource = reinterpret_cast<CCompatGlFunctions::ShaderSource>(address("glShaderSource"));
    functions.compileShader = reinterpret_cast<CCompatGlFunctions::CompileShader>(address("glCompileShader"));
    functions.getShader = reinterpret_cast<CCompatGlFunctions::GetShader>(address("glGetShaderiv"));
    functions.shaderInfoLog = reinterpret_cast<CCompatGlFunctions::InfoLog>(address("glGetShaderInfoLog"));
    functions.programInfoLog = reinterpret_cast<CCompatGlFunctions::InfoLog>(address("glGetProgramInfoLog"));
    functions.deleteShader = reinterpret_cast<CCompatGlFunctions::DeleteShader>(address("glDeleteShader"));
    functions.createProgram = reinterpret_cast<CCompatGlFunctions::CreateProgram>(address("glCreateProgram"));
    functions.attachShader = reinterpret_cast<CCompatGlFunctions::AttachShader>(address("glAttachShader"));
    functions.linkProgram = reinterpret_cast<CCompatGlFunctions::LinkProgram>(address("glLinkProgram"));
    functions.getProgram = reinterpret_cast<CCompatGlFunctions::GetProgram>(address("glGetProgramiv"));
    functions.deleteProgram = reinterpret_cast<CCompatGlFunctions::DeleteProgram>(address("glDeleteProgram"));
    functions.useProgram = reinterpret_cast<CCompatGlFunctions::UseProgram>(address("glUseProgram"));
    functions.getUniform = reinterpret_cast<CCompatGlFunctions::GetUniform>(address("glGetUniformLocation"));
    functions.uniformInteger = reinterpret_cast<CCompatGlFunctions::UniformInteger>(address("glUniform1i"));
#else
    functions.activeTexture = glActiveTexture;
    functions.uniform3 = glUniform3f;
    functions.createShader = glCreateShader;
    functions.shaderSource = glShaderSource;
    functions.compileShader = glCompileShader;
    functions.getShader = glGetShaderiv;
    functions.shaderInfoLog = glGetShaderInfoLog;
    functions.programInfoLog = glGetProgramInfoLog;
    functions.deleteShader = glDeleteShader;
    functions.createProgram = glCreateProgram;
    functions.attachShader = glAttachShader;
    functions.linkProgram = glLinkProgram;
    functions.getProgram = glGetProgramiv;
    functions.deleteProgram = glDeleteProgram;
    functions.useProgram = glUseProgram;
    functions.getUniform = glGetUniformLocation;
    functions.uniformInteger = glUniform1i;
#endif
    return functions;
}

inline std::string CompatShaderLog(const CCompatGlFunctions& functions,
    GLuint object, bool program) {
    const auto read = program ? functions.programInfoLog : functions.shaderInfoLog;
    if (!read) return {};
    GLint length = 0;
    if (program) functions.getProgram(object, 0x8B84, &length);
    else functions.getShader(object, 0x8B84, &length);
    if (length <= 1) return {};
    if (length > 65536) length = 65536;
    std::string message(size_t(length), '\0');
    GLsizei written = 0;
    read(object, length, &written, message.data());
    if (written < 0) written = 0;
    if (written < length) message.resize(size_t(written));
    return message;
}

inline GLuint CompileCompatShader(const CCompatGlFunctions& functions,
    GLenum type, const char* source, std::string* diagnostic = nullptr) {
#ifdef __ANDROID__
    const std::string translated = AndroidShader(source, type == GL_VERTEX_SHADER);
    source = translated.c_str();
#endif
    const GLuint shader = functions.createShader(type);
    if (!shader) {
        if (diagnostic) *diagnostic = "The graphics device could not create a shader.";
        return 0;
    }
    functions.shaderSource(shader, 1, &source, nullptr);
    functions.compileShader(shader);
    GLint compiled = 0;
    functions.getShader(shader, 0x8B81, &compiled);
    if (!compiled) {
        if (diagnostic) {
            const auto message = CompatShaderLog(functions, shader, false);
            *diagnostic = type == 0x8B31 ? "Vertex shader: " : "Fragment shader: ";
            *diagnostic += message.empty() ? "The driver did not provide a compiler message." : message;
        }
        functions.deleteShader(shader);
        return 0;
    }
    return shader;
}

inline GLuint LinkCompatProgram(const CCompatGlFunctions& functions,
    const char* vertexSource, const char* fragmentSource, std::string* diagnostic = nullptr) {
    if (diagnostic) diagnostic->clear();
    if (!functions.valid()) {
        if (diagnostic) *diagnostic = "Required OpenGL shader functions are unavailable.";
        return 0;
    }
    const GLuint vertex = CompileCompatShader(functions, 0x8B31, vertexSource, diagnostic);
    if (!vertex) return 0;
    const GLuint fragment = CompileCompatShader(functions, 0x8B30, fragmentSource, diagnostic);
    if (!fragment) {
        functions.deleteShader(vertex);
        return 0;
    }
    const GLuint program = functions.createProgram();
    if (!program) {
        if (diagnostic) *diagnostic = "The graphics device could not create a shader program.";
        functions.deleteShader(vertex);
        functions.deleteShader(fragment);
        return 0;
    }
    functions.attachShader(program, vertex);
    functions.attachShader(program, fragment);
    functions.linkProgram(program);
    functions.deleteShader(vertex);
    functions.deleteShader(fragment);
    GLint linked = 0;
    functions.getProgram(program, 0x8B82, &linked);
    if (!linked) {
        if (diagnostic) {
            const auto message = CompatShaderLog(functions, program, true);
            *diagnostic = "Shader link: ";
            *diagnostic += message.empty() ? "The driver did not provide a linker message." : message;
        }
        functions.deleteProgram(program);
        return 0;
    }
    return program;
}

#undef REVCS_COMPAT_GL_API
