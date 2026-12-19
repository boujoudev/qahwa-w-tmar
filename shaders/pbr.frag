#version 410 core
// Physically Based Rendering (PBR), metallic/roughness model, Cook-Torrance BRDF.
// It replaces TP 9's Phong: same idea (diffuse + specular per light), but the amounts follow real physics,
// so the same material looks right under any light (sunset courtyard, desert noon, lanterns...).
in vec3 vPos;
in vec2 vUV;
in mat3 vTBN;
layout(location = 0) out vec4 FragColor;
layout(location = 1) out vec3 AmbientOut; // the ambient part alone: SSAO darkens only this (in post.frag)

uniform sampler2D albedoMap;  // base colour (sRGB texture -> decoded to linear by the GPU)
uniform sampler2D normalMap;  // tangent-space normals, OpenGL convention (+Y up)
uniform sampler2D armMap;     // R = ambient occlusion, G = roughness, B = metallic
uniform vec3 baseColor;       // multiplies the albedo texture (glTF convention)
uniform float roughnessFactor;
uniform float metallicFactor;
uniform bool useNormalMap;
uniform vec3 emissive;
uniform float emissiveScale;  // lanterns on/off (0..1, can fade)
uniform int pattern;          // 0 = texture only, 1 = zellige, 2 = kilim, 3 = palm frond, 4 = sand ripples

uniform sampler2DShadow shadowMap;
uniform mat4 LightViewProj;
uniform bool shadowsOn;
uniform float shadowSoftness; // PCF radius in texels
uniform float shadowOffset;   // normal offset in metres: ~1.5 shadow-map texels (bigger map area -> bigger texels)

uniform vec3 viewPos;
uniform vec3 sunDir;          // direction TOWARDS the sun
uniform vec3 sunColor;        // colour * intensity (HDR: can be > 1)
uniform vec3 skyAmbient;      // without IBL: flat light coming from the sky (above)
uniform vec3 groundAmbient;   // without IBL: flat light bounced from the ground (below)

// image-based lighting (phase 4), see ibl.cpp
uniform bool iblOn;
uniform samplerCube irradianceMap;
uniform samplerCube prefilterMap;
uniform sampler2D brdfLUT;
uniform float prefilterMaxLod;
uniform mat3 envRot;          // world direction -> direction in the sky photo (the photo can be turned)
uniform float bounce;         // strength of the light bounced by the courtyard walls
uniform bool inCourtyard;     // the sky is only partly visible there
uniform float fogDensity;     // aerial perspective (desert haze), per metre
uniform float skyScale;       // dusk: the sky gets dimmer (1 = as in the photo)

#define MAX_LIGHTS 8
uniform int numLights;
uniform vec3 lightPos[MAX_LIGHTS];
uniform vec3 lightColor[MAX_LIGHTS];

const float PI = 3.14159265;

// D: how many micro-facets face the half-vector H (GGX / Trowbridge-Reitz). Rough -> wide, dim highlight.
float distributionGGX(float NdotH, float rough) {
    float a = rough * rough, a2 = a * a;
    float d = NdotH * NdotH * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d);
}
// G: micro-facets hiding each other (shadowing/masking), Smith + Schlick-GGX.
float geometrySmith(float NdotV, float NdotL, float rough) {
    float k = (rough + 1.0) * (rough + 1.0) / 8.0;
    return (NdotV / (NdotV * (1.0 - k) + k)) * (NdotL / (NdotL * (1.0 - k) + k));
}
// F: Fresnel, surfaces reflect more at grazing angles (Schlick approximation).
vec3 fresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

// ---------- shadows ----------
// Project the point into the sun's view; the comparison sampler returns 1 = lit, 0 = in shadow.
// PCF (percentage-closer filtering): average 16 comparisons around the point -> soft shadow edges.
float sunShadow(vec3 N) {
    if (!shadowsOn) return 1.0;
    vec3 p = vPos + N * shadowOffset;              // normal offset: avoids self-shadowing "acne"
    vec4 ls = LightViewProj * vec4(p, 1.0);
    vec3 c = ls.xyz / ls.w * 0.5 + 0.5;            // clip space -> [0,1] texture coords + depth
    if (c.z > 1.0) return 1.0;
    vec2 texel = shadowSoftness / vec2(textureSize(shadowMap, 0));
    float lit = 0.0;
    for (int x = -2; x <= 1; x++)
        for (int y = -2; y <= 1; y++)
            lit += texture(shadowMap, vec3(c.xy + (vec2(x, y) + 0.5) * texel, c.z));
    return lit / 16.0;
}

// ---------- procedural patterns (colour computed from the uv coordinates) ----------
float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); } // pseudo-random 0..1

// Zellige: the classic 8-pointed star (khatam) = a square united with the same square turned 45°.
// sd = signed distance to a shape's border (< 0 inside). Grout lines are where |sd| is small.
vec3 zellige(vec2 uv, out float grout) {
    vec2 cell = floor(uv);
    vec2 p = fract(uv) - 0.5;                                  // -0.5..0.5 inside one tile
    vec2 a = abs(p);
    float sdStar = min(max(a.x, a.y) - 0.22, (a.x + a.y) * 0.7071 - 0.22);
    vec2 q = 0.5 - a;                                          // distance to the tile corner
    float sdCorner = (q.x + q.y) * 0.7071 - 0.12;              // small diamond at each corner
    float sdBorder = 0.5 - max(a.x, a.y);                      // the square edge between tiles
    grout = 1.0 - smoothstep(0.006, 0.014, min(min(abs(sdStar), abs(sdCorner)), sdBorder));
    bool alt = mod(cell.x + cell.y, 2.0) > 0.5;
    vec3 green = vec3(0.02, 0.22, 0.12), blue = vec3(0.02, 0.09, 0.32);
    vec3 ochre = vec3(0.55, 0.32, 0.05), white = vec3(0.82, 0.8, 0.74);
    // hand-made tiles: each piece's glaze is slightly lighter/darker (piece id = cell + which shape)
    float piece = sdStar < 0.0 ? 0.0 : sdCorner < 0.0 ? floor(p.x + 0.5) * 2.0 + floor(p.y + 0.5) + 1.0 : 5.0;
    float v = 0.8 + 0.35 * hash(cell * 7.3 + piece);
    if (sdStar < 0.0) return (alt ? green : blue) * v;
    if (sdCorner < 0.0) return ochre * v;
    return white * (0.9 + 0.1 * v);
}
// Kilim rug: bands of diamonds (lozenges) in red, orange, black and cream, like Algerian woven rugs.
vec3 kilim(vec2 uv) {
    float band = floor(uv.y * 2.5);
    vec2 p = vec2(fract(uv.x * 2.0) - 0.5, fract(uv.y * 2.5) - 0.5);
    float d = abs(p.x) + abs(p.y);
    vec3 red = vec3(0.45, 0.04, 0.03), orange = vec3(0.7, 0.28, 0.04), black = vec3(0.03), cream = vec3(0.7, 0.62, 0.48);
    vec3 bg = mod(band, 2.0) < 1.0 ? red : black;
    vec3 c = d < 0.3 ? (d < 0.15 ? cream : orange) : bg;
    float edge = min(uv.x, 2.6 - uv.x);                         // fringed border around the rug
    if (min(edge, min(uv.y, 1.8 - uv.y)) < 0.08) c = cream;
    // woven look: threads every ~3 mm (warp x weft) + slightly uneven dye per row of knots
    float weave = 0.82 + 0.18 * abs(sin(uv.x * 900.0) * sin(uv.y * 900.0));
    return c * weave * (0.9 + 0.2 * hash(floor(uv * vec2(60.0, 300.0))));
}

// Date-palm frond (uv.x: 0 at the trunk -> 1 at the tip, uv.y: 0..1 across). A stem (rachis) carrying
// ~90 narrow leaflets per side, slanted towards the tip. 1 = leaf, 0 = hole (discarded).
float frond(vec2 uv, out float id) {
    float s = abs(uv.y * 2.0 - 1.0);                    // 0 on the stem, 1 at the edge
    float side = step(0.5, uv.y);
    float k = uv.x * 50.0 - s * 1.5;                    // slanted stripes
    id = floor(k) + side * 1000.0;
    if (s < 0.06) return 1.0;                           // the stem itself
    if (uv.x < 0.12) return 0.0;                        // bare petiole near the trunk
    float len = 0.75 + 0.25 * hash(vec2(id, 1.0));      // leaflets have slightly different lengths
    return (fract(k) < 0.6 * (1.0 - 0.5 * s) && s < len) ? 1.0 : 0.0;
}

// ---------- how much of the sky does a point in the courtyard see? ----------
// IBL alone would light every point as if it stood in an open field. In the courtyard the sky is only seen
// through the square opening of the patio (|x|,|z| < 3.8 m at the roof, y = 7.6 m). From under a gallery it is
// seen first through the arcade, approximated by a square hole at the height of the arches.
// The visible patch of sky is then a rectangle; Lambert's formula gives its exact cosine-weighted solid angle
// ("form factor") = the fraction of the diffuse light of a full sky that this point still receives.
const float ROOF_Y = 7.6, ROOF_HALF = 3.8, ARCADE_HALF = 4.0;

// sky window = rectangle [lo, hi] (xz) at height ROOF_Y, as seen from p. false = no sky visible at all
bool skyWindow(vec3 p, out vec2 lo, out vec2 hi) {
    lo = vec2(-ROOF_HALF); hi = vec2(ROOF_HALF);
    float lid = 0.0;                                     // under a gallery: height of the arcade "hole"
    if (max(abs(p.x), abs(p.z)) > ARCADE_HALF) lid = p.y < 3.7 ? 2.9 : p.y < 6.9 ? 6.2 : 0.0;
    if (lid > p.y) {
        // project the arcade hole up to the roof plane (central projection from p), keep the overlap
        float k = (ROOF_Y - p.y) / (lid - p.y);
        lo = max(lo, p.xz + (vec2(-ARCADE_HALF) - p.xz) * k);
        hi = min(hi, p.xz + (vec2(ARCADE_HALF) - p.xz) * k);
    }
    return all(lessThan(lo, hi));
}

float skyVisibility(vec3 p, vec3 n) {
    if (!inCourtyard || p.y >= ROOF_Y) return 1.0;
    vec2 lo, hi;
    if (!skyWindow(p, lo, hi)) return 0.0;
    vec3 c[4] = vec3[](vec3(lo.x, ROOF_Y, lo.y), vec3(hi.x, ROOF_Y, lo.y), vec3(hi.x, ROOF_Y, hi.y), vec3(lo.x, ROOF_Y, hi.y));
    float sum = 0.0;
    for (int i = 0; i < 4; i++) {                       // Lambert: sum over the edges of angle x (n . edge normal)
        vec3 a = normalize(c[i] - p), b = normalize(c[(i + 1) % 4] - p);
        vec3 axb = cross(a, b);
        float l = length(axb);
        if (l > 1e-6) sum += acos(clamp(dot(a, b), -1.0, 1.0)) * dot(n, axb / l);
    }
    float seen = clamp(-sum / (2.0 * PI), 0.0, 1.0);    // form factor of the window
    float open = max(0.5 + 0.5 * n.y, 0.02);            // form factor of the whole sky half-space, for this normal
    return clamp(seen / open, 0.0, 1.0);
}

// does the single ray p + t*dir leave the courtyard through the opening? (for mirror reflections)
float rayToSky(vec3 p, vec3 dir) {
    if (!inCourtyard || p.y >= ROOF_Y) return 1.0;
    if (dir.y <= 0.0) return 0.0;
    vec2 lo, hi;
    if (!skyWindow(p, lo, hi)) return 0.0;
    vec2 q = p.xz + dir.xz * (ROOF_Y - p.y) / dir.y;    // where the ray crosses the roof plane
    return all(greaterThan(q, lo)) && all(lessThan(q, hi)) ? 1.0 : 0.0;
}

vec3 fresnelSchlickRoughness(float cosTheta, vec3 F0, float rough) { // rough surfaces: weaker grazing Fresnel
    return F0 + (max(vec3(1.0 - rough), F0) - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

// Light reflected towards the eye from one light (direction L, incoming radiance).
vec3 shade(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, float rough, float metal, vec3 F0) {
    vec3 H = normalize(V + L);
    float NdotL = max(dot(N, L), 0.0), NdotV = max(dot(N, V), 1e-4), NdotH = max(dot(N, H), 0.0);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);
    vec3 specular = distributionGGX(NdotH, rough) * geometrySmith(NdotV, NdotL, rough) * F / (4.0 * NdotV * NdotL + 1e-4);
    vec3 kD = (1.0 - F) * (1.0 - metal);  // energy not reflected is diffused (metals don't diffuse)
    return (kD * albedo / PI + specular) * radiance * NdotL;
}

void main() {
    vec4 albedoTex = texture(albedoMap, vUV);
    float leafId = 0.0;
    if (pattern == 3) albedoTex.a = frond(vUV, leafId);
#ifdef ALPHA_TEST
    if (albedoTex.a < 0.5) discard;                // leaves: cut-out transparency (only in this shader variant:
#endif                                             // a shader that can discard disables Apple's hidden-surface removal)
    vec3 albedo = albedoTex.rgb * baseColor;
    vec3 arm = texture(armMap, vUV).rgb;
    float ao = arm.r;
    float rough = clamp(arm.g * roughnessFactor, 0.04, 1.0);
    float metal = arm.b * metallicFactor;

    vec3 geomN = normalize(vTBN[2]);
    float side = 1.0;
#ifdef ALPHA_TEST
    if (dot(geomN, viewPos - vPos) < 0.0) side = -1.0; // thin leaves are seen from both sides: use the side we look at
#endif
    geomN *= side;
    vec3 N = geomN;
    if (useNormalMap) {
        vec3 n = texture(normalMap, vUV).xyz * 2.0 - 1.0;   // [0,1] colour -> [-1,1] vector
        N = normalize(vTBN * n) * side;                     // tangent space -> world space
    }

    if (pattern == 1) {                            // glazed tiles: shiny, grout is matte
        float grout;
        albedo = zellige(vUV, grout);
        vec2 tilt = vec2(hash(floor(vUV) + 0.5), hash(floor(vUV) + 3.7)) - 0.5;
        N = normalize(N + vTBN * vec3(tilt * 0.06, 0.0)); // each tile tilted a little -> broken reflections
        rough = mix(0.12, 0.9, grout);
        albedo = mix(albedo, vec3(0.25, 0.23, 0.2), grout);
    } else if (pattern == 2) {
        albedo = kilim(vUV);
    } else if (pattern == 3) {                     // each leaflet a slightly different green, dry yellow tips
        albedo *= 0.75 + 0.5 * hash(vec2(leafId, 7.0));
        albedo = mix(albedo, vec3(0.32, 0.25, 0.1), smoothstep(0.85, 1.0, vUV.x) * 0.7);
    } else if (pattern == 4) {
        // wind ripples: little waves of sand ~12 cm apart, across the wind. Only the normal changes (bump):
        // N is tilted by the slope of the wave. Faded out when a ripple becomes smaller than a pixel (no shimmer).
        float phase = (vPos.z + 0.35 * sin(vPos.x * 0.9) + 0.2 * sin(vPos.x * 2.3 + vPos.z * 0.7)) * 50.0;
        float fade = 1.0 - smoothstep(0.4, 1.5, fwidth(phase));
        N = normalize(N - vec3(0.0, 0.0, cos(phase) * 0.3 * fade));
    }
    vec3 V = normalize(viewPos - vPos);
    vec3 F0 = mix(vec3(0.04), albedo, metal);  // reflectance at 0°: ~4% for non-metals, tinted for metals

    // sun = directional light (parallel rays, no distance falloff)
    float sunVis = sunShadow(geomN);
    vec3 color = shade(N, V, normalize(sunDir), sunColor * sunVis, albedo, rough, metal, F0);
    if (pattern == 3)                              // leaves are thin: sunlight shines THROUGH them (translucency)
        color += albedo * sunColor * sunVis * 0.25 * max(dot(-N, sunDir), 0.0) * (0.5 + pow(max(dot(-V, sunDir), 0.0), 4.0));

    // point lights (lanterns): light gets weaker with the square of the distance (inverse-square law)
    for (int i = 0; i < numLights; i++) {
        vec3 d = lightPos[i] - vPos;
        float dist2 = dot(d, d);
        color += shade(N, V, d * inversesqrt(dist2), lightColor[i] / dist2, albedo, rough, metal, F0);
    }

    vec3 ambient;
    if (iblOn) {
        // image-based lighting = the same diffuse + specular split, with the whole sky as the light
        float NdotV = max(dot(N, V), 1e-4);
        vec3 F = fresnelSchlickRoughness(NdotV, F0, rough);
        vec3 kD = (1.0 - F) * (1.0 - metal);
        vec3 R = reflect(-V, N);
        vec3 irr = texture(irradianceMap, envRot * N).rgb * skyScale;
        vec3 pre = textureLod(prefilterMap, envRot * R, rough * prefilterMaxLod).rgb * skyScale;
        vec2 ab = texture(brdfLUT, vec2(NdotV, rough)).rg;
        // the courtyard hides most of the sky: what is hidden is replaced by light bounced off the walls
        // (sky light + sunlight on the upper walls, both reflected by ~white lime)
        float vd = skyVisibility(vPos, N);
        // deep under a gallery the hidden directions see shaded walls and ceilings: less bounce there
        vec3 bounced = bounce * (texture(irradianceMap, envRot * vec3(0, 1, 0)).rgb * 0.3 * skyScale + sunColor * 0.04)
                     * (0.3 + 0.7 * sqrt(vd));
        float vs = mix(rayToSky(vPos, R), vd, rough);   // mirror-like: the exact ray; rough: like the diffuse
        vec3 diffuse = kD * albedo * mix(bounced, irr, vd);
        vec3 specular = mix(bounced, pre, vs) * (F * ab.x + ab.y);
        ambient = (diffuse + specular) * ao;
    } else {
        // phase 3 hemisphere light, kept for comparison: sky above, ground below
        ambient = mix(groundAmbient, skyAmbient, N.y * 0.5 + 0.5) * albedo * (1.0 - metal * 0.5) * ao;
    }
    color += ambient + emissive * emissiveScale;

    // aerial perspective: far away, the air between us and the object adds its own colour (the sky's)
    if (fogDensity > 0.0) {
        float dist = length(viewPos - vPos);
        vec3 airColor = textureLod(prefilterMap, envRot * normalize(vec3(-V.x, max(-V.y, 0.02), -V.z)), 3.0).rgb * skyScale
                      + sunColor * 0.02 * pow(max(dot(-V, sunDir), 0.0), 8.0); // brighter towards the sun
        float f = 1.0 - exp(-dist * fogDensity);
        color = mix(color, airColor, f);
        ambient *= 1.0 - f;                      // what's left of it after the fog
    }
    AmbientOut = ambient;

    FragColor = vec4(color, 1.0); // linear HDR value: may be > 1, tone mapping comes later
}
