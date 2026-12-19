#version 410 core
// Billboard: the quad is built in VIEW space (x right, y up on the screen), so it always faces the camera.
layout(location = 0) in vec4 aPosSize;  // per particle: world position + size
layout(location = 1) in float aAlpha;
uniform mat4 View, Proj;
uniform vec2 stretch;     // (1,1) = round puff; sand dust is wide and flat
out vec2 vCorner;
out float vAlpha;
void main() {
    vCorner = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0; // (-1,-1) (1,-1) (-1,1) (1,1): a triangle strip
    vAlpha = aAlpha;
    vec4 viewPos = View * vec4(aPosSize.xyz, 1.0);
    viewPos.xy += vCorner * stretch * aPosSize.w;
    gl_Position = Proj * viewPos;
}
