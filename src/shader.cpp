#include "shader.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

std::string readFile(const std::string& path) {
    std::ifstream f(path);
    if (!f) { fprintf(stderr, "Cannot open %s\n", path.c_str()); exit(1); }
    std::stringstream ss; ss << f.rdbuf();
    return ss.str();
}

static GLuint compile(GLenum type, const std::string& path, const std::string& defines) {
    std::string src = readFile(std::string(ROOT_DIR) + "shaders/" + path);
    size_t eol = src.find('\n');                  // after "#version ..."
    src.insert(eol + 1, defines);
    const char* c = src.c_str();
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &c, nullptr);
    glCompileShader(s);
    GLint ok; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096]; glGetShaderInfoLog(s, sizeof log, nullptr, log);
        fprintf(stderr, "Shader compile error in %s:\n%s\n", path.c_str(), log);
        exit(1);
    }
    return s;
}

Shader::Shader(const std::string& vertPath, const std::string& fragPath, const std::string& defines) {
    GLuint v = compile(GL_VERTEX_SHADER, vertPath, defines), f = compile(GL_FRAGMENT_SHADER, fragPath, defines);
    id = glCreateProgram();
    glAttachShader(id, v); glAttachShader(id, f);
    glLinkProgram(id);
    GLint ok; glGetProgramiv(id, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096]; glGetProgramInfoLog(id, sizeof log, nullptr, log);
        fprintf(stderr, "Link error (%s + %s):\n%s\n", vertPath.c_str(), fragPath.c_str(), log);
        exit(1);
    }
    glDeleteShader(v); glDeleteShader(f); // the program keeps the compiled code
}
