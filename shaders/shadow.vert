#version 410 core
// Depth-only pass from the sun: we only need the position (+ uv for cut-out leaves).
layout(location = 0) in vec3 aPos;
layout(location = 2) in vec2 aUV;
uniform mat4 Model;
uniform mat4 LightViewProj;
uniform vec2 uvScale;
out vec2 vUV;
void main() {
    vUV = aUV * uvScale;
    gl_Position = LightViewProj * (Model * vec4(aPos, 1.0));
}
