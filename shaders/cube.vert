#version 410 core
// Used to render INTO a cubemap face: the cube's position is also the direction we look in.
layout(location = 0) in vec3 aPos;
uniform mat4 ViewProj;
out vec3 vDir;
void main() {
    vDir = aPos;
    gl_Position = ViewProj * vec4(aPos, 1.0);
}
