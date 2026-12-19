#version 410 core
// Last pass: anti-aliasing of the final (tone-mapped, gamma) image, onto the screen.
// It reads ONE 8-bit texture 9 times; doing it on the composite directly would redo all its work 9 times.
in vec2 vUV;
out vec4 FragColor;
uniform sampler2D ldr;
uniform bool fxaaOn;

vec3 tex(vec2 uv) { return texture(ldr, uv).rgb; }
float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); } // perceived brightness

// FXAA (Fast Approximate Anti-Aliasing, T. Lottes): find edges from brightness differences with the
// 4 diagonal neighbours, estimate the edge direction, and blur a little ALONG the edge (never across it).
vec3 fxaa(vec2 uv) {
    vec2 px = 1.0 / vec2(textureSize(ldr, 0));
    vec3 cM = tex(uv);
    float lNW = luma(tex(uv + vec2(-1, -1) * px)), lNE = luma(tex(uv + vec2(1, -1) * px));
    float lSW = luma(tex(uv + vec2(-1, 1) * px)), lSE = luma(tex(uv + vec2(1, 1) * px));
    float lM = luma(cM);
    float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
    float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
    if (lMax - lMin < max(0.0312, lMax * 0.125)) return cM;   // flat area: nothing to smooth

    vec2 dir = vec2(-((lNW + lNE) - (lSW + lSE)), (lNW + lSW) - (lNE + lSE)); // perpendicular to the gradient
    float reduce = max((lNW + lNE + lSW + lSE) * 0.25 * (1.0 / 8.0), 1.0 / 128.0);
    dir = clamp(dir / (min(abs(dir.x), abs(dir.y)) + reduce), -8.0, 8.0) * px;

    vec3 a = 0.5 * (tex(uv + dir * (1.0 / 3.0 - 0.5)) + tex(uv + dir * (2.0 / 3.0 - 0.5)));
    vec3 b = a * 0.5 + 0.25 * (tex(uv - dir * 0.5) + tex(uv + dir * 0.5));
    float lB = luma(b);
    return (lB < lMin || lB > lMax) ? a : b;  // the wide blur went past the edge -> use the narrow one
}

void main() {
    FragColor = vec4(fxaaOn ? fxaa(vUV) : texture(ldr, vUV).rgb, 1.0);
}
