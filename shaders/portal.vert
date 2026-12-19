#version 410 core
layout(location = 0) in vec3 aPos;
uniform mat4 Model;      // portal space -> world
uniform mat4 ViewProj;
out vec3 vLocal;         // position in portal space (doorway in z = 0, metres)
void main() {
    vLocal = aPos;
    gl_Position = ViewProj * Model * vec4(aPos, 1.0);
}
