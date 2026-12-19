#version 410 core
// Equirectangular photo -> cubemap: turn the direction into (longitude, latitude) = (u, v) in the photo.
in vec3 vDir;
out vec4 FragColor;
uniform sampler2D equirect;
const float PI = 3.14159265;
void main() {
    vec3 d = normalize(vDir);
    vec2 uv = vec2(atan(d.z, d.x) / (2.0 * PI) + 0.5, 0.5 - asin(d.y) / PI); // row 0 of the image = straight up
    FragColor = vec4(texture(equirect, uv).rgb, 1.0);
}
