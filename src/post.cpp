#include "post.h"
#include <cstdio>

static GLuint makeTex(GLenum internal, GLenum format, GLenum type, int w, int h) {
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, internal, w, h, 0, format, type, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

void HdrTarget::resize(int width, int height) {
    if (width == w && height == h) return;
    w = width; h = height;
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &color);
    glDeleteTextures(1, &depth);
    glDeleteTextures(1, &ambient);

    color = makeTex(GL_R11F_G11F_B10F, GL_RGB, GL_FLOAT, w, h);
    ambient = makeTex(GL_R11F_G11F_B10F, GL_RGB, GL_FLOAT, w, h);
    depth = makeTex(GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, w, h); // readable later (SSAO...)
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, ambient, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
    GLenum bufs[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};   // shaders write both (MRT)
    glDrawBuffers(2, bufs);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) fprintf(stderr, "HDR FBO incomplete\n");
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void ColorTarget::resize(int width, int height, GLenum internal) {
    if (width == w && height == h) return;
    w = width; h = height;
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &tex);
    GLenum format = internal == GL_R8 ? GL_RED : internal == GL_RG16F ? GL_RG : internal == GL_RGBA8 ? GL_RGBA : GL_RGB;
    tex = makeTex(internal, format, internal == GL_R8 || internal == GL_RGBA8 ? GL_UNSIGNED_BYTE : GL_FLOAT, w, h);
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) fprintf(stderr, "post FBO incomplete\n");
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void drawFullscreen() {
    static GLuint vao = 0; // core profile needs a VAO bound even when there are no vertex attributes
    if (!vao) glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}
