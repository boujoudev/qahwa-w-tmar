#version 410 core
// Background: a cube around the camera. Only the camera ROTATION is used (the sky is infinitely far:
// walking never brings it closer), and z = w puts it at depth 1.0, behind everything.
layout(location = 0) in vec3 aPos;
uniform mat4 ViewRotProj;
out vec3 vDir;
void main() {
    vDir = aPos;
    gl_Position = (ViewRotProj * vec4(aPos, 1.0)).xyww;
}
