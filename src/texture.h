#pragma once
#include <glad/glad.h>
#include <string>
#include "mesh.h"

// Loads a PNG/JPG with stb_image and uploads it (TP 8 steps, without the .raw limits).
// srgb = true for colour images (albedo): the GPU converts them to linear light before lighting.
// Data textures (normal, roughness...) are already linear, so srgb = false.
// Results are cached: loading the same file twice returns the same texture.
GLuint loadTexture(const std::string& path, bool srgb);

// 1x1 texture of one colour. Used when a material has no texture, so the shader can always sample:
// white albedo/ARM (then the factors decide), flat normal (0.5, 0.5, 1) = "no bump".
GLuint solidTexture(unsigned char r, unsigned char g, unsigned char b);

// A Poly Haven PBR set in assets/textures/<name>/ (diff.jpg, nor_gl.jpg, arm.jpg).
// uvScale = how many times the texture repeats per metre.
Material loadMaterial(const std::string& name, float uvScale = 1.0f);
