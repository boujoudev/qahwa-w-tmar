#version 410 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
layout(location = 3) in vec3 aTangent;

uniform mat4 Model;      // object -> world
uniform mat4 ViewProj;   // world -> clip   (Projection * View, TP 4)
uniform vec2 uvScale;

out vec3 vPos;     // world-space position (lighting is computed in world space, TP 9)
out vec2 vUV;
out mat3 vTBN;     // tangent, bitangent, normal: rotates normal-map vectors into world space

void main() {
    vec4 world = Model * vec4(aPos, 1.0);
    vPos = world.xyz;
    vUV = aUV * uvScale;

    mat3 nm = mat3(transpose(inverse(Model)));          // normal matrix (TP 9)
    vec3 N = normalize(nm * aNormal);
    vec3 T = normalize(mat3(Model) * aTangent);
    T = normalize(T - dot(T, N) * N);                   // Gram-Schmidt: make T exactly perpendicular to N
    vTBN = mat3(T, cross(N, T), N);

    gl_Position = ViewProj * world;
}
