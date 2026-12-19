#version 410 core
// Specular IBL, part 1: the sky as seen in a mirror of a given roughness.
// A rough surface reflects a cone of directions around the mirror direction. We average the sky over the
// GGX lobe (the same D term as pbr.frag), choosing the sample directions where the lobe is strong
// ("importance sampling", with the Hammersley low-discrepancy sequence = evenly spread random numbers).
in vec3 vDir;
out vec4 FragColor;
uniform samplerCube sky;
uniform float roughness;
uniform float skySize;   // resolution of the sky cubemap, to pick the right blur (mip) per sample
const float PI = 3.14159265;
const uint SAMPLES = 512u;

vec2 hammersley(uint i) { return vec2(float(i) / float(SAMPLES), float(bitfieldReverse(i)) * 2.3283064365386963e-10); }

// a half-vector H distributed like GGX around N
vec3 importanceSampleGGX(vec2 Xi, vec3 N, float a) {
    float phi = 2.0 * PI * Xi.x;
    float cosT = sqrt((1.0 - Xi.y) / (1.0 + (a * a - 1.0) * Xi.y));
    float sinT = sqrt(1.0 - cosT * cosT);
    vec3 up = abs(N.z) < 0.999 ? vec3(0, 0, 1) : vec3(1, 0, 0);
    vec3 T = normalize(cross(up, N)), B = cross(N, T);
    return normalize(T * cos(phi) * sinT + B * sin(phi) * sinT + N * cosT);
}

void main() {
    vec3 N = normalize(vDir), V = N;   // approximation: we look straight at the surface
    float a = roughness * roughness;
    vec3 sum = vec3(0.0);
    float weight = 0.0;
    for (uint i = 0u; i < SAMPLES; i++) {
        vec3 H = importanceSampleGGX(hammersley(i), N, a);
        vec3 L = normalize(2.0 * dot(V, H) * H - V);           // reflect V around H
        float NdotL = dot(N, L);
        if (NdotL <= 0.0) continue;
        // a sample that stands for a big solid angle should read a blurrier sky (filtered importance sampling):
        // fewer samples needed, no "fireflies"
        float NdotH = max(dot(N, H), 0.0);
        float d = NdotH * NdotH * (a * a - 1.0) + 1.0;
        float D = a * a / (PI * d * d);
        float pdf = D * 0.25 + 1e-4;                           // (D * NdotH) / (4 * HdotV), with N = V
        float saSample = 1.0 / (float(SAMPLES) * pdf);
        float saTexel = 4.0 * PI / (6.0 * skySize * skySize);
        float lod = roughness == 0.0 ? 0.0 : 0.5 * log2(saSample / saTexel);
        sum += textureLod(sky, L, lod).rgb * NdotL;
        weight += NdotL;
    }
    FragColor = vec4(sum / weight, 1.0);
}
