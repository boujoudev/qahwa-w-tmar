#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <string>
#include <unordered_map>

// A linked GLSL program (vertex + fragment). Same idea as LoadShaders() from TP 3,
// plus small helpers to set uniforms by name (glGetUniformLocation + glUniform*).
struct Shader {
    GLuint id = 0;
    Shader() = default;
    // paths relative to shaders/. defines (e.g. "#define ALPHA_TEST\n") is inserted after the #version line,
    // so one source file can be compiled into several variants.
    Shader(const std::string& vertPath, const std::string& fragPath, const std::string& defines = "");

    void use() const { glUseProgram(id); }
    // glGetUniformLocation is a slow string search in the driver: ask once per name, then remember
    GLint loc(const char* name) const {
        auto it = cache.find(name);
        if (it != cache.end()) return it->second;
        return cache[name] = glGetUniformLocation(id, name);
    }
    mutable std::unordered_map<std::string, GLint> cache;
    void set(const char* n, int v) const { glUniform1i(loc(n), v); }
    void set(const char* n, float v) const { glUniform1f(loc(n), v); }
    void set(const char* n, const glm::vec2& v) const { glUniform2fv(loc(n), 1, &v[0]); }
    void set(const char* n, const glm::vec3& v) const { glUniform3fv(loc(n), 1, &v[0]); }
    void set(const char* n, const glm::vec4& v) const { glUniform4fv(loc(n), 1, &v[0]); }
    void set(const char* n, const glm::mat3& m) const { glUniformMatrix3fv(loc(n), 1, GL_FALSE, &m[0][0]); }
    void set(const char* n, const glm::mat4& m) const { glUniformMatrix4fv(loc(n), 1, GL_FALSE, &m[0][0]); }
};

std::string readFile(const std::string& path); // exits with a message if the file is missing
