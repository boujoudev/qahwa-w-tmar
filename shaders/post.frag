#version 410 core
// Composite pass: HDR scene + SSAO + bloom + god rays -> exposure -> tone mapping -> gamma.
// Writes an 8-bit image; fxaa.frag then smooths its edges onto the screen.
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D hdrScene;
uniform float exposure;   // like a camera's exposure: scales the light before tone mapping
uniform int toneMap;      // 0 = none (clip), 1 = Reinhard, 2 = ACES
uniform bool gammaOn;
uniform sampler2D sceneDepth;
uniform float haze;       // heat-haze strength (0 = off: only in the desert)
uniform float time;       // seconds, animates the shimmer
uniform sampler2D bloomTex;   // the blurred light (bloom mip chain, already summed)
uniform float bloomStrength;  // how much of it is mixed in (a few %: real lenses scatter a little light)
uniform sampler2D raysTex;    // god rays (how much sunlit sky is "seen" along the line to the sun)
uniform vec3 raysColor;       // sun colour x strength x how much we face the sun
uniform int debugView;        // 0 = final image, 1 = SSAO, 2 = bloom, 3 = god rays (to show each pass alone)
uniform sampler2D ssaoTex;    // ambient occlusion (1 = open, 0 = fully hidden)
uniform sampler2D ambientTex; // the scene's ambient light alone (2nd render target)

// Heat haze: air just above hot sand is less dense, so light bends (refraction) and the far landscape
// wobbles. We read the image a little to the side, with a wavy pattern that drifts up over time, more for
// far pixels (the light crossed more hot air). The depth buffer tells how far each pixel is.
vec2 heatHaze(vec2 uv) {
    if (haze <= 0.0) return uv;
    float z = texture(sceneDepth, uv).r * 2.0 - 1.0;           // depth buffer -> NDC
    float n = 0.05, f = 500.0;                                 // the camera's near / far planes
    float dist = 2.0 * n * f / (f + n - z * (f - n));          // -> metres (inverse of the perspective)
    float k = haze * 0.0012 * smoothstep(20.0, 150.0, dist) * (z < 1.0 ? 1.0 : 0.3);
    vec2 wave = vec2(sin(uv.y * 260.0 - time * 7.0 + 2.0 * sin(uv.x * 37.0)),
                     cos(uv.y * 190.0 - time * 5.0 + uv.x * 23.0));
    return uv + wave * k * vec2(1.0, 0.5);
}

// ACES filmic curve (Krzysztof Narkowicz fit): soft shoulder for highlights, a bit of contrast, like film.
vec3 aces(vec3 x) {
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

// HDR texel -> final screen colour
vec3 display(vec2 uv) {
    vec3 c = texture(hdrScene, uv).rgb;
    c -= texture(ambientTex, uv).rgb * (1.0 - texture(ssaoTex, uv).r); // SSAO: remove the hidden part of the ambient
    c = mix(c, texture(bloomTex, uv).rgb, bloomStrength);  // energy-conserving: a bit of each pixel's light is spread
    c += texture(raysTex, uv).r * raysColor;
    c *= exposure;
    if (toneMap == 1) c = c / (1.0 + c);       // Reinhard: simple, a bit washed out
    else if (toneMap == 2) c = aces(c);
    else c = clamp(c, 0.0, 1.0);               // no tone mapping: everything above 1 is burnt white
    if (gammaOn) c = pow(c, vec3(1.0 / 2.2));  // linear light -> sRGB-ish encoding the screen expects
    return c;
}

void main() {
    if (debugView == 1) { FragColor = vec4(vec3(texture(ssaoTex, vUV).r), 1.0); return; }
    if (debugView == 2) { FragColor = vec4(aces(texture(bloomTex, vUV).rgb * exposure), 1.0); return; }
    if (debugView == 3) { FragColor = vec4(vec3(texture(raysTex, vUV).r * 3.0), 1.0); return; }
    FragColor = vec4(display(heatHaze(vUV)), 1.0);
}
