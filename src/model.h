#pragma once
#include "mesh.h"
#include <string>
#include <vector>

// A 3D model file (glTF, OBJ, FBX...) loaded with Assimp. It replaces the hand-written
// loadOBJ of TP 6: same result (vertex arrays), but it also reads materials and textures.
struct Model {
    std::vector<Mesh> meshes;
    Model() = default;
    explicit Model(const std::string& path); // path relative to assets/
};
