#version 410 core
// Nothing to output: the depth is written automatically. Leaves still need their cut-out, otherwise their
// shadow would be a solid rectangle (ALPHA_TEST variant only). Same cut-out as pbr.frag, or a leaf's shadow
// wouldn't match the leaf.
in vec2 vUV;
uniform sampler2D albedoMap;
uniform int pattern;
float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
void main() {
#ifdef ALPHA_TEST
    if (pattern == 3) {                            // palm frond: same as frond() in pbr.frag
        float s = abs(vUV.y * 2.0 - 1.0), k = vUV.x * 50.0 - s * 1.5;
        float id = floor(k) + step(0.5, vUV.y) * 1000.0;
        bool leaf = s < 0.06 || (vUV.x >= 0.12 && fract(k) < 0.6 * (1.0 - 0.5 * s) && s < 0.75 + 0.25 * hash(vec2(id, 1.0)));
        if (!leaf) discard;
    } else if (texture(albedoMap, vUV).a < 0.5) discard;
#endif
}
