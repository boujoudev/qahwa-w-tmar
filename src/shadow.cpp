#include "shadow.h"
#include <glm/gtc/matrix_transform.hpp>
#include <cstdio>

void ShadowMap::init() {
    glGenTextures(1, &depth);
    glBindTexture(GL_TEXTURE_2D, depth);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, size, size, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    // LINEAR + COMPARE: the hardware compares depths for us and blends the 4 nearest results
    // (a free 2x2 soft filter). In GLSL the texture is read through a sampler2DShadow.
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    // outside the map = "lit": border depth 1.0 is the farthest possible
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    float border[] = {1, 1, 1, 1};
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);

    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
    glDrawBuffer(GL_NONE); // depth only, no colour
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) fprintf(stderr, "Shadow FBO incomplete\n");
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

bool ShadowMap::begin(glm::vec3 sunDir, glm::vec3 center, float half) {
    if (sunDir == lastSun) return false; // static scene + same sun = same shadows: skip the pass
    lastSun = sunDir;
    // a camera placed far away towards the sun, looking at the centre. Orthographic projection
    // because the sun's rays are parallel (no perspective).
    glm::vec3 up = std::abs(sunDir.y) > 0.99f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
    glm::mat4 view = glm::lookAt(center + glm::normalize(sunDir) * (3.0f * half), center, up);
    glm::mat4 proj = glm::ortho(-half, half, -half, half, 0.1f, 6.0f * half); // depth range grows with the area
    lightViewProj = proj * view;

    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, size, size);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(2.0f, 4.0f); // push depths slightly away from the sun: avoids "shadow acne" stripes
    return true;
}

void ShadowMap::end(int w, int h) {
    glDisable(GL_POLYGON_OFFSET_FILL);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w, h);
}
