#version 410 core
// 4x4 blur of the noisy SSAO, skipping neighbours at a different depth (so occlusion doesn't
// leak across the silhouette of a column onto the wall far behind it). The SSAO pass stored each pixel's
// depth next to its occlusion, so one texture read gives both.
in vec2 vUV;
out float FragColor;
uniform sampler2D ssaoRaw;   // r = occlusion, g = view-space z
void main() {
    vec2 px = 1.0 / vec2(textureSize(ssaoRaw, 0));
    float z0 = texture(ssaoRaw, vUV).g, sum = 0.0, wsum = 0.0;
    for (int x = -2; x < 2; x++)
        for (int y = -2; y < 2; y++) {
            vec2 s = texture(ssaoRaw, vUV + (vec2(x, y) + 0.5) * px).rg;
            float w = max(0.0, 1.0 - abs(s.g - z0) / (0.05 * abs(z0) + 0.05));
            sum += s.r * w;
            wsum += w;
        }
    FragColor = wsum > 0.0 ? sum / wsum : 1.0;
}
