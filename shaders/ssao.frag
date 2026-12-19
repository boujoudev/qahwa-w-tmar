#version 410 core
// SSAO (screen-space ambient occlusion, Crytek 2007 / hemisphere version).
// For each pixel: rebuild its 3D position from the depth buffer, then test points in a small half-sphere
// above the surface. A test point that ends up BEHIND what the camera sees (deeper than the depth buffer
// there) is inside some geometry: that direction is blocked. Occlusion = fraction of blocked points.
// Corners, the foot of a column, the gap under the meida get darker: sky light reaches them less.
in vec2 vUV;
out vec2 FragColor;   // (occlusion, view-space depth): the blur needs both
uniform sampler2D sceneDepth;
uniform mat4 proj, invProj;
uniform vec3 kernel[16];      // test points in a unit half-sphere (z up), more of them close to the centre
uniform float radius;         // metres
uniform float strength;

vec3 viewPosAt(vec2 uv) {     // depth buffer -> position in view space (inverse of the projection)
    float d = texture(sceneDepth, uv).r;
    vec4 p = invProj * vec4(vec3(uv, d) * 2.0 - 1.0, 1.0);
    return p.xyz / p.w;
}

void main() {
    if (texture(sceneDepth, vUV).r >= 1.0) { FragColor = vec2(1.0, -1e4); return; }   // sky
    vec3 P = viewPosAt(vUV);
    // the normal from neighbouring depths; take the closer neighbour on each axis so we don't
    // differentiate across an edge (that would tilt the normal of the silhouette pixels)
    vec2 px = 1.0 / vec2(textureSize(sceneDepth, 0));
    vec3 l = viewPosAt(vUV - vec2(px.x, 0)), r = viewPosAt(vUV + vec2(px.x, 0));
    vec3 d = viewPosAt(vUV - vec2(0, px.y)), u = viewPosAt(vUV + vec2(0, px.y));
    vec3 dx = abs(r.z - P.z) < abs(P.z - l.z) ? r - P : P - l;
    vec3 dy = abs(u.z - P.z) < abs(P.z - d.z) ? u - P : P - d;
    vec3 N = normalize(cross(dx, dy));

    // a random rotation around N, repeating every 4x4 pixels: the blur pass (4x4) then removes the pattern
    ivec2 q = ivec2(gl_FragCoord.xy) & 3;
    float a = 6.2831853 * float(q.x * 4 + q.y) / 16.0 + 0.7;
    vec3 rnd = vec3(cos(a), sin(a), 0.0);
    vec3 T = normalize(rnd - N * dot(rnd, N));
    mat3 TBN = mat3(T, cross(N, T), N);

    float occ = 0.0;
    for (int i = 0; i < 16; i++) {
        vec3 S = P + TBN * kernel[i] * radius;            // test point (view space)
        vec4 c = proj * vec4(S, 1.0);
        vec2 suv = c.xy / c.w * 0.5 + 0.5;                // where it lands on screen
        float sceneZ = viewPosAt(suv).z;                  // what the camera sees there
        // blocked if the visible surface is in front of the test point (view space looks down -z),
        // but ignore surfaces much farther than the radius (a pillar far in front isn't touching us)
        float range = smoothstep(0.0, 1.0, radius / abs(P.z - sceneZ));
        occ += (sceneZ >= S.z + 0.02 ? 1.0 : 0.0) * range;
    }
    FragColor = vec2(pow(1.0 - occ / 16.0, strength), P.z);
}
