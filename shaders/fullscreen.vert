#version 410 core
// One triangle that covers the whole screen, built from gl_VertexID (no vertex buffer needed).
// Vertices: (-1,-1) (3,-1) (-1,3): the part inside [-1,1] is exactly the screen.
out vec2 vUV;
void main() {
    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vUV = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
