#pragma once
#include <glad/glad.h>

// HDR render target. The scene is drawn into a floating-point colour texture (values can go above 1.0,
// like real light: the sun is far brighter than a white wall) plus a depth texture.
// GL_R11F_G11F_B10F = 3 small floats in 32 bits: HDR at the memory cost of a normal 8-bit RGBA image.
// No MSAA (it cost ~5 ms at Retina resolution): edges are smoothed afterwards by FXAA in post.frag.
struct HdrTarget {
    int w = 0, h = 0;
    GLuint fbo = 0, color = 0, depth = 0;
    GLuint ambient = 0;   // 2nd colour target: the ambient light alone (SSAO darkens only that, in post)

    void resize(int width, int height);   // (re)creates the textures when the window size changes
    void bind() const { glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, w, h); }
};

// Colour-only target for the post passes (SSAO, bloom mips, god rays), often smaller than the screen.
struct ColorTarget {
    int w = 0, h = 0;
    GLuint fbo = 0, tex = 0;
    void resize(int width, int height, GLenum internal);  // GL_R8, GL_RG16F, GL_RGBA8 or GL_R11F_G11F_B10F
    void bind() const { glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, w, h); }
};

void drawFullscreen(); // the full-screen triangle from fullscreen.vert
