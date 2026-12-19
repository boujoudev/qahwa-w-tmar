#version 410 core
// The portal surface. The other world was just rendered from the "virtual camera" into otherWorld, with the
// same projection, so the right colour for this pixel is simply at the same SCREEN position (gl_FragCoord).
// That's why the doorway looks like a window and not like a picture: it updates with every move of the head.
in vec3 vLocal;
layout(location = 0) out vec4 FragColor;
layout(location = 1) out vec4 AmbientOut;   // the scene's 2nd target: no ambient light here (0)
uniform sampler2D otherWorld;
uniform vec2 screenSize;
uniform float open;       // 0 = closed (shimmer only) .. 1 = fully open
uniform float time;
uniform float a, R, J;    // the doorway shape (DoorShape)

float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p) {     // value noise (same idea as the dunes, phase 4)
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}
// signed distance to the doorway outline (< 0 inside): union of the jamb rectangle and the arch circle
float doorway(vec2 p) {
    float d = sqrt(R * R - a * a);
    vec2 q = vec2(abs(p.x) - a, abs(p.y - J * 0.5) - J * 0.5);
    float rect = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0);
    return min(rect, length(p - vec2(0.0, J + d)) - R);
}

void main() {
    vec3 other = texture(otherWorld, gl_FragCoord.xy / screenSize).rgb;
    vec2 p = vLocal.xy;
    // closed: a golden heat-shimmer, like hot air over sand, slowly rising
    float n = noise(p * 4.0 + vec2(0.0, -time * 0.8)) * 0.6 + noise(p * 9.0 + vec2(time * 0.3, -time * 1.7)) * 0.4;
    vec3 shimmer = vec3(1.6, 0.85, 0.35) * (0.35 + 0.9 * n);
    // opening: a disc of "the other world" grows from the middle of the doorway, with a wavy edge
    float reveal = smoothstep(0.0, 0.12, open * 2.4 - length(p - vec2(0.0, J * 0.8)) + 0.15 * (n - 0.5));
    vec3 c = mix(shimmer, other, reveal);
    // glowing rim along the outline (HDR values > 1: phase 7's bloom will make it glow)
    float rim = exp(-abs(doorway(p)) * 30.0) * (0.7 + 0.3 * sin(time * 2.0 + p.y * 5.0));
    c += vec3(4.0, 2.0, 0.7) * rim * (0.4 + 0.6 * open);
    FragColor = vec4(c, 1.0);
    AmbientOut = vec4(0.0);
}
