#version 410 core
// Specular IBL, part 2 ("split sum", Karis / Unreal Engine 4). The full integral of sky x BRDF is split in
// (prefiltered sky) x (integral of the BRDF alone). The second part only depends on N·V and roughness,
// so it fits in a 2D table: Fresnel ~ F0 * scale + bias -> we store (scale, bias) in red and green.
in vec2 vUV;          // x = N·V, y = roughness
out vec2 FragColor;
const float PI = 3.14159265;
const uint SAMPLES = 1024u;

vec2 hammersley(uint i) { return vec2(float(i) / float(SAMPLES), float(bitfieldReverse(i)) * 2.3283064365386963e-10); }
vec3 importanceSampleGGX(vec2 Xi, float a) {   // around N = +Z
    float phi = 2.0 * PI * Xi.x;
    float cosT = sqrt((1.0 - Xi.y) / (1.0 + (a * a - 1.0) * Xi.y));
    float sinT = sqrt(1.0 - cosT * cosT);
    return vec3(cos(phi) * sinT, sin(phi) * sinT, cosT);
}
float G1(float NdotX, float k) { return NdotX / (NdotX * (1.0 - k) + k); }

void main() {
    float NdotV = max(vUV.x, 1e-3), rough = vUV.y;
    float a = rough * rough, k = a / 2.0;                 // k for IBL (pbr.frag uses the k for direct light)
    vec3 V = vec3(sqrt(1.0 - NdotV * NdotV), 0.0, NdotV);
    float A = 0.0, B = 0.0;
    for (uint i = 0u; i < SAMPLES; i++) {
        vec3 H = importanceSampleGGX(hammersley(i), a);
        vec3 L = normalize(2.0 * dot(V, H) * H - V);
        float NdotL = max(L.z, 0.0), NdotH = max(H.z, 0.0), VdotH = max(dot(V, H), 0.0);
        if (NdotL > 0.0) {
            float Gvis = G1(NdotV, k) * G1(NdotL, k) * VdotH / (NdotH * NdotV);
            float Fc = pow(1.0 - VdotH, 5.0);
            A += (1.0 - Fc) * Gvis;
            B += Fc * Gvis;
        }
    }
    FragColor = vec2(A, B) / float(SAMPLES);
}
