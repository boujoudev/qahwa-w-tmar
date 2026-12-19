#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#include "texture.h"
#include <cstdio>
#include <map>

GLuint loadTexture(const std::string& path, bool srgb) {
    static std::map<std::string, GLuint> cache;
    if (auto it = cache.find(path); it != cache.end()) return it->second;

    int w, h, n;
    stbi_set_flip_vertically_on_load(false); // glTF/Poly Haven uv already has (0,0) at the top-left of the image
    unsigned char* data = stbi_load(path.c_str(), &w, &h, &n, 0);
    if (!data) { fprintf(stderr, "Cannot load texture %s\n", path.c_str()); return cache[path] = 0; }

    GLenum fmt = n == 1 ? GL_RED : n == 3 ? GL_RGB : GL_RGBA;
    GLenum internal = n == 1 ? GL_R8 : n == 3 ? (srgb ? GL_SRGB8 : GL_RGB8) : (srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8);

    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1); // rows of RGB images are not always 4-byte aligned
    glTexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, fmt, GL_UNSIGNED_BYTE, data);
    glGenerateMipmap(GL_TEXTURE_2D); // smaller copies of the image -> no shimmering far away
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameterf(GL_TEXTURE_2D, 0x84FE /*GL_TEXTURE_MAX_ANISOTROPY*/, 8.0f); // sharp textures at grazing angles
    stbi_image_free(data);
    return cache[path] = tex;
}

GLuint solidTexture(unsigned char r, unsigned char g, unsigned char b) {
    unsigned char px[3] = {r, g, b};
    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, 1, 1, 0, GL_RGB, GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    return tex;
}

Material loadMaterial(const std::string& name, float uvScale) {
    std::string dir = std::string(ROOT_DIR) + "assets/textures/" + name + "/";
    Material m;
    m.albedo = loadTexture(dir + "diff.jpg", true);
    m.normal = loadTexture(dir + "nor_gl.jpg", false);
    m.arm = loadTexture(dir + "arm.jpg", false);
    m.roughness = m.metallic = 1.0f; // the ARM texture holds the real values; factors just multiply them
    m.uvScale = glm::vec2(uvScale);
    return m;
}
