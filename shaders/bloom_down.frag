#version 410 core
// Bloom, step 1: shrink the image again and again (each mip = half the size of the previous).
// 13 taps around the pixel (Jimenez, "Next generation post processing in Call of Duty: AW", 2014):
// a wide, smooth filter, so the bloom doesn't flicker or look blocky when things move.
in vec2 vUV;
out vec3 FragColor;
uniform sampler2D src;
uniform bool karis;   // first step only: tame tiny super-bright pixels (the sun disc, glints)

float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
// Karis average: weight each group by 1/(1+brightness), so one burning pixel can't light a whole blob
vec3 group(vec3 a, vec3 b, vec3 c, vec3 d) {
    vec3 s = (a + b + c + d) * 0.25;
    return karis ? s / (1.0 + luma(s)) : s;
}
void main() {
    vec2 t = 1.0 / vec2(textureSize(src, 0));
    vec3 a = texture(src, vUV + t * vec2(-2, 2)).rgb, b = texture(src, vUV + t * vec2(0, 2)).rgb, c = texture(src, vUV + t * vec2(2, 2)).rgb;
    vec3 d = texture(src, vUV + t * vec2(-2, 0)).rgb, e = texture(src, vUV).rgb,                 f = texture(src, vUV + t * vec2(2, 0)).rgb;
    vec3 g = texture(src, vUV + t * vec2(-2, -2)).rgb, h = texture(src, vUV + t * vec2(0, -2)).rgb, i = texture(src, vUV + t * vec2(2, -2)).rgb;
    vec3 j = texture(src, vUV + t * vec2(-1, 1)).rgb, k = texture(src, vUV + t * vec2(1, 1)).rgb;
    vec3 l = texture(src, vUV + t * vec2(-1, -1)).rgb, m = texture(src, vUV + t * vec2(1, -1)).rgb;
    // 5 overlapping 2x2 groups: the centre one counts for half, the 4 corner ones for 1/8 each
    vec3 r = group(j, k, l, m) * 0.5
           + (group(a, b, d, e) + group(b, c, e, f) + group(d, e, g, h) + group(e, f, h, i)) * 0.125;
    FragColor = max(r, vec3(0.0));
}
