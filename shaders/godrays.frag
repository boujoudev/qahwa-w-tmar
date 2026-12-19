#version 410 core
// God rays / light shafts (K. Mitchell, GPU Gems 3 ch. 13): a radial blur towards the sun on screen.
// Source = the pixels where we see the sky, brighter near the sun. Marching from each pixel to the sun and
// adding up that source spreads it along lines that all meet at the sun: where an arch, a wall or palm
// fronds hide the sky, the lines carry nothing, and their shadows become dark shafts between bright ones.
in vec2 vUV;
out float FragColor;
uniform sampler2D sceneDepth;
uniform vec2 sunUV;           // the sun's position on screen (can be off screen)
uniform float aspect;

float source(vec2 uv) {
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) return 0.0;
    float sky = texture(sceneDepth, uv).r >= 1.0 ? 1.0 : 0.0;
    vec2 d = (uv - sunUV) * vec2(aspect, 1.0);
    return sky * exp(-dot(d, d) * 12.0);       // the sky glows mostly around the sun
}

void main() {
    const int N = 48;
    vec2 step = (sunUV - vUV) * (0.9 / float(N));     // cover 90% of the way to the sun
    // start each pixel's march at a random fraction of a step: hides the banding of a few samples
    float j = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    vec2 uv = vUV + step * j;
    float sum = 0.0, w = 1.0;
    for (int i = 0; i < N; i++) {
        sum += source(uv) * w;
        w *= 0.965;                                   // decay: far samples count less (the rays fade out)
        uv += step;
    }
    FragColor = sum / float(N);
}
