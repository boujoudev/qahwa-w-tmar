#pragma once
#include <glad/glad.h>
#include <glm/glm.hpp>
#include <functional>
#include <string>
#include <vector>

// Same idea as STRVertex from TP 5, with the attributes needed for realistic lighting:
// normal (lighting, TP 9), uv (textures, TP 8), tangent (normal mapping, phase 2).
struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
    glm::vec3 tangent;
};

struct Material {
    GLuint albedo = 0, normal = 0, arm = 0; // arm = AO (r), Roughness (g), Metallic (b), packed in one texture
    glm::vec3 baseColor{1.0f};              // used when there is no albedo texture
    float roughness = 0.8f, metallic = 0.0f;
    glm::vec2 uvScale{1.0f};                // >1 repeats the texture (GL_REPEAT, TP 8)
    glm::vec3 emissive{0.0f};               // light the surface gives off itself (lantern glass)
    bool alphaTest = false;                 // cut-out transparency (leaves): pixels with alpha < 0.5 are discarded
    int pattern = 0;                        // procedural colour pattern in the shader: 0 none, 1 zellige, 2 kilim rug
    std::string name;                       // material name from the model file
};

// One VAO + VBO + IBO (TP 3 + TP 6), drawn with glDrawElements.
struct Mesh {
    GLuint vao = 0, vbo = 0, ibo = 0;
    GLsizei count = 0;
    Material material;
    std::vector<Vertex> verts;   // CPU copy, used to merge static meshes (batching)
    std::vector<unsigned> indices;

    Mesh() = default;
    Mesh(const std::vector<Vertex>& v, const std::vector<unsigned>& idx);
    void draw() const {
        glBindVertexArray(vao);
        glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_INT, nullptr);
    }
};

bool sameMaterial(const Material& a, const Material& b);

// Procedural shapes (modelled in code). Sizes are in metres.
Mesh makePlane(float w, float d);
Mesh makeBox(glm::vec3 size);
Mesh makeSphere(float radius, int segments = 48, int rings = 24);

// Surface P(u, v) with u, v in [0, 1], sampled on a nu x nv grid. Normals and tangents are computed
// from the partial derivatives: N = dP/dv x dP/du (finite differences).
Mesh makeParametric(int nu, int nv, const std::function<glm::vec3(float u, float v)>& P, glm::vec2 uvSize);

// Surface of revolution ("lathe"): a 2D profile of (radius, height) points turned around the Y axis.
Mesh makeLathe(const std::vector<glm::vec2>& profile, int segments = 64);

// Wall panel with a horseshoe-arch opening, standing on y = 0, centred on x = 0, facing +Z.
// W x H x T = panel size; halfOpening = half the width at the base of the arch; R = arch radius (> halfOpening).
Mesh makeArchPanel(float W, float H, float T, float halfOpening, float R);

// Doorway shape shared by both portals: straight jambs (|x| < a, 0 <= y <= J), then a horseshoe arch of radius R
// whose circle passes through the tops of the jambs.
struct DoorShape { float a = 0.75f, R = 0.85f, J = 1.9f; };

// The portal "window": the doorway outline (in the z = 0 plane) extruded backwards by depth, as a closed solid.
// Front = +Z. Drawn with the other world's image, so it still covers the view while the camera passes through z = 0.
Mesh makePortalSurface(const DoorShape& s, float depth);
