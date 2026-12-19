#include "model.h"
#include "texture.h"
#include <assimp/GltfMaterial.h>
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <glm/gtc/type_ptr.hpp>
#include <cstdio>
#include <cstdlib>

static GLuint tex(const aiMaterial* m, aiTextureType type, const std::string& dir, bool srgb) {
    aiString p;
    if (m->GetTexture(type, 0, &p) != AI_SUCCESS) return 0;
    return loadTexture(dir + p.C_Str(), srgb);
}

// A glTF file is a tree of nodes; each node has its own transform (like glPushMatrix in TP 2).
// We bake those transforms into the vertices so the model can be drawn with one Model matrix.
static void walk(const aiNode* node, const aiScene* sc, glm::mat4 parent, const std::string& dir, Model& out) {
    glm::mat4 local = glm::transpose(glm::make_mat4(&node->mTransformation.a1)); // Assimp is row-major
    glm::mat4 xf = parent * local;
    glm::mat3 nxf = glm::transpose(glm::inverse(glm::mat3(xf))); // normal matrix (TP 9)

    for (unsigned i = 0; i < node->mNumMeshes; i++) {
        const aiMesh* m = sc->mMeshes[node->mMeshes[i]];
        std::vector<Vertex> v(m->mNumVertices);
        for (unsigned k = 0; k < m->mNumVertices; k++) {
            auto& p = m->mVertices[k]; auto& n = m->mNormals[k];
            v[k].position = glm::vec3(xf * glm::vec4(p.x, p.y, p.z, 1));
            v[k].normal = glm::normalize(nxf * glm::vec3(n.x, n.y, n.z));
            if (m->mTextureCoords[0]) v[k].uv = {m->mTextureCoords[0][k].x, m->mTextureCoords[0][k].y};
            if (m->mTangents) { auto& t = m->mTangents[k]; v[k].tangent = glm::normalize(glm::mat3(xf) * glm::vec3(t.x, t.y, t.z)); }
        }
        std::vector<unsigned> idx;
        for (unsigned f = 0; f < m->mNumFaces; f++)
            for (unsigned j = 0; j < m->mFaces[f].mNumIndices; j++) idx.push_back(m->mFaces[f].mIndices[j]);

        Mesh mesh(v, idx);
        const aiMaterial* mat = sc->mMaterials[m->mMaterialIndex];
        mesh.material.albedo = tex(mat, aiTextureType_BASE_COLOR, dir, true);
        if (!mesh.material.albedo) mesh.material.albedo = tex(mat, aiTextureType_DIFFUSE, dir, true);
        mesh.material.normal = tex(mat, aiTextureType_NORMALS, dir, false);
        mesh.material.arm = tex(mat, aiTextureType_GLTF_METALLIC_ROUGHNESS, dir, false);
        aiColor4D c;
        if (mat->Get(AI_MATKEY_BASE_COLOR, c) == AI_SUCCESS) mesh.material.baseColor = {c.r, c.g, c.b};
        mat->Get(AI_MATKEY_ROUGHNESS_FACTOR, mesh.material.roughness);
        mat->Get(AI_MATKEY_METALLIC_FACTOR, mesh.material.metallic);
        mesh.material.name = mat->GetName().C_Str();
        aiString alphaMode;
        if (mat->Get(AI_MATKEY_GLTF_ALPHAMODE, alphaMode) == AI_SUCCESS) mesh.material.alphaTest = alphaMode == aiString("MASK");
        out.meshes.push_back(mesh);
    }
    for (unsigned i = 0; i < node->mNumChildren; i++) walk(node->mChildren[i], sc, xf, dir, out);
}

Model::Model(const std::string& path) {
    std::string full = std::string(ROOT_DIR) + "assets/" + path;
    Assimp::Importer imp;
    const aiScene* sc = imp.ReadFile(full, aiProcess_Triangulate | aiProcess_GenSmoothNormals |
                                           aiProcess_CalcTangentSpace | aiProcess_JoinIdenticalVertices);
    if (!sc || !sc->mRootNode) {
        fprintf(stderr, "Assimp cannot load %s: %s\n(run: python3 tools/fetch_assets.py)\n", full.c_str(), imp.GetErrorString());
        exit(1);
    }
    walk(sc->mRootNode, sc, glm::mat4(1), full.substr(0, full.find_last_of('/') + 1), *this);
}
