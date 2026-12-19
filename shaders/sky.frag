#version 410 core
in vec3 vDir;
layout(location = 0) out vec4 FragColor;
layout(location = 1) out vec4 AmbientOut;   // the scene's 2nd target: no ambient light here (0)
uniform samplerCube sky;
uniform mat3 envRot;        // turns the photo around the vertical axis
uniform vec3 sunDir, sunColor;
uniform float skyScale;     // dusk dims the sky
void main() {
    vec3 d = normalize(vDir);
    vec3 c = texture(sky, envRot * d).rgb * skyScale;
    // the sun was taken out of the photo: draw it back as a disc 0.53° wide (its real size).
    // radiance = irradiance / solid angle of the disc. Clamped to what the R11G11B10F target can store.
    float cosR = 0.999989, solidAngle = 2.0 * 3.14159265 * (1.0 - cosR);
    float disc = smoothstep(cosR - 4e-6, cosR + 4e-6, dot(d, sunDir));
    c += min(sunColor / solidAngle, vec3(6e4)) * disc;
    FragColor = vec4(c, 1.0);
    AmbientOut = vec4(0.0);
}
