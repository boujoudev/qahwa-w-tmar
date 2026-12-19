#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>

// Shadow mapping for the sun (a directional light).
// Pass 1: render the scene's DEPTH from the sun's point of view into a texture (the "shadow map").
// Pass 2 (normal render): for each pixel, project it into the sun's view and compare its depth with the
// stored one. If something closer to the sun was stored, the pixel is in shadow.
struct ShadowMap {
    int size = 2048;
    GLuint fbo = 0, depth = 0;
    glm::mat4 lightViewProj{1.0f};  // world -> sun's clip space

    void init();
    // sun = direction towards the sun; the orthographic box covers a square of halfSize around center
    // returns false when the sun has not moved: the map from last time is still valid, nothing to draw
    bool begin(glm::vec3 sunDir, glm::vec3 center, float halfSize);
    glm::vec3 lastSun{0.0f};
    void end(int screenW, int screenH);
};
