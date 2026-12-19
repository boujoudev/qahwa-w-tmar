#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <string>

// Image-Based Lighting (IBL): a 360° HDR photo of a real sky lights the scene.
// Everything below is computed ONCE at load time (render-to-texture), then only read while drawing.
struct Environment {
    GLuint sky = 0;          // cubemap 1024²/face (+ mips): the background, and the source for the others
    GLuint irradiance = 0;   // cubemap 32²: for each normal N, the diffuse light from the whole sky (cosine-weighted)
    GLuint prefilter = 0;    // cubemap 256², 6 mips: the sky blurred for roughness 0, 0.2, ... 1 (glossy reflections)
    GLuint brdfLut = 0;      // 512² RG table: Fresnel scale + bias by (N·V, roughness), the "split-sum" trick
    int prefilterMips = 6;
    glm::vec3 sunDir{0, 1, 0}; // direction TO the sun, found in the photo
    glm::vec3 sunColor{0};     // its irradiance (energy per m²): drawn as a directional light with shadows
};

Environment loadEnvironment(const std::string& hdrPath);

// Unit cube (positions ±1): drawn from inside to render the sky
void drawCube();
