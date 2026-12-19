#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <functional>
#include <vector>
#include "shader.h"

// Soft round quads that always face the camera ("billboards"), all in ONE instanced draw call.
// Used by the two particle systems below; each one simulates its particles on the CPU (a few hundred).
struct Billboards {
    GLuint vao = 0, vbo = 0;
    Shader shader;
    void init();
    // data = per particle (x, y, z, size, alpha), already sorted back to front
    void draw(const std::vector<float>& data, const glm::mat4& view, const glm::mat4& proj, glm::vec3 light,
              glm::vec2 stretch = glm::vec2(1.0f));
};

// Steam rising from the teapot: born at the spout, rises and spreads.
struct Steam {
    struct Particle { glm::vec3 pos, vel; float age, life, seed; };
    std::vector<Particle> ps;
    float toSpawn = 0.0f;
    Billboards bb;

    void init() { bb.init(); }
    void update(float dt, glm::vec3 from, bool emitting);
    void draw(const glm::mat4& view, const glm::mat4& proj, glm::vec3 eye, glm::vec3 light);
};

// Sand blown by the wind in the oasis: puffs of dust skimming the dunes, only around the viewer
// (no need to simulate a 640 m desert: what's far away is replaced near us).
struct Sand {
    struct Particle { glm::vec3 pos; glm::vec2 vel; float h, age, life, seed; };  // h = height above the sand
    std::vector<Particle> ps;
    Billboards bb;

    void init() { bb.init(); }
    void update(float dt, glm::vec3 eye, glm::vec2 wind, const std::function<float(float, float)>& ground);
    void draw(const glm::mat4& view, const glm::mat4& proj, glm::vec3 eye, glm::vec3 light);
};
