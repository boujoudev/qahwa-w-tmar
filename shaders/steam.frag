#version 410 core
in vec2 vCorner;
in float vAlpha;
layout(location = 0) out vec4 FragColor;
layout(location = 1) out vec4 AmbientOut;   // the scene's 2nd target: no ambient light here (0)
uniform vec3 light;   // light the steam scatters towards us (lanterns + sky)
void main() {
    float a = exp(-dot(vCorner, vCorner) * 3.5) * vAlpha;  // soft round puff (gaussian), no texture needed
    FragColor = vec4(light * a, a);                         // premultiplied alpha
    AmbientOut = vec4(0.0);
}
