#version 410 core
// Bloom, step 2: go back up the mip chain. Each smaller mip is blown up with a 3x3 "tent" filter and ADDED
// (blending GL_ONE, GL_ONE) onto the next bigger one. Small mips = wide glow, big mips = tight glow:
// added together they give the long soft tail real lenses (and eyes) have around bright lights.
in vec2 vUV;
out vec3 FragColor;
uniform sampler2D src;
uniform float filterRadius;   // in uv units
void main() {
    float x = filterRadius, y = filterRadius * float(textureSize(src, 0).x) / float(textureSize(src, 0).y);
    vec3 s = texture(src, vUV).rgb * 4.0;
    s += (texture(src, vUV + vec2(-x, 0)).rgb + texture(src, vUV + vec2(x, 0)).rgb +
          texture(src, vUV + vec2(0, -y)).rgb + texture(src, vUV + vec2(0, y)).rgb) * 2.0;
    s += texture(src, vUV + vec2(-x, -y)).rgb + texture(src, vUV + vec2(x, -y)).rgb +
         texture(src, vUV + vec2(-x, y)).rgb + texture(src, vUV + vec2(x, y)).rgb;
    FragColor = s / 16.0;
}
