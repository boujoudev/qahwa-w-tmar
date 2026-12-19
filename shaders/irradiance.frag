#version 410 core
// Diffuse IBL. A matte surface with normal N receives light from the whole hemisphere around N,
// each direction weighted by cos(angle to N) (Lambert, TP 9). We add up the sky over that hemisphere
// (a Riemann sum in spherical coordinates). Result: "how much sky light reaches a surface facing N".
in vec3 vDir;
out vec4 FragColor;
uniform samplerCube sky;
const float PI = 3.14159265;
void main() {
    vec3 N = normalize(vDir);
    vec3 up = abs(N.y) < 0.999 ? vec3(0, 1, 0) : vec3(1, 0, 0);
    vec3 right = normalize(cross(up, N));
    up = cross(N, right);

    vec3 sum = vec3(0.0);
    float count = 0.0;
    const float step = 0.025;                                   // ~1.4 degrees
    for (float phi = 0.0; phi < 2.0 * PI; phi += step)          // around N
        for (float theta = 0.0; theta < 0.5 * PI; theta += step) { // from N down to the horizon
            vec3 t = vec3(sin(theta) * cos(phi), sin(theta) * sin(phi), cos(theta)); // tangent space
            vec3 dir = t.x * right + t.y * up + t.z * N;
            // cos(theta) = Lambert; sin(theta) = rings near the horizon are bigger than near the pole
            sum += textureLod(sky, dir, 4.0).rgb * cos(theta) * sin(theta);
            count++;
        }
    FragColor = vec4(PI * sum / count, 1.0);
}
