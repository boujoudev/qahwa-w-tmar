#include "ibl.h"
#include "mesh.h"
#include "post.h"
#include "shader.h"
#include <stb_image.h>
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace glm;

void drawCube() {
    static Mesh box = makeBox(vec3(2.0f)); // created on first use (needs the GL context)
    box.draw();
}

static GLuint makeCube(int size, bool mips) {
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_CUBE_MAP, t);
    for (int f = 0; f < 6; f++)
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, 0, GL_RGB16F, size, size, 0, GL_RGB, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, mips ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    for (GLenum w : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R})
        glTexParameteri(GL_TEXTURE_CUBE_MAP, w, GL_CLAMP_TO_EDGE);
    if (mips) glGenerateMipmap(GL_TEXTURE_CUBE_MAP); // allocates the mip levels
    return t;
}

// Render a shader into the 6 faces of a cubemap: a camera with a 90° field of view at the centre of a
// cube, looking at each face in turn, sees exactly that face. (The "up" vectors follow the cubemap convention.)
static void renderToCube(const Shader& s, GLuint cube, int size, int mip) {
    const mat4 proj = perspective(radians(90.0f), 1.0f, 0.1f, 10.0f);
    const mat4 views[6] = {
        lookAt(vec3(0), vec3(1, 0, 0), vec3(0, -1, 0)),  lookAt(vec3(0), vec3(-1, 0, 0), vec3(0, -1, 0)),
        lookAt(vec3(0), vec3(0, 1, 0), vec3(0, 0, 1)),   lookAt(vec3(0), vec3(0, -1, 0), vec3(0, 0, -1)),
        lookAt(vec3(0), vec3(0, 0, 1), vec3(0, -1, 0)),  lookAt(vec3(0), vec3(0, 0, -1), vec3(0, -1, 0))};
    glViewport(0, 0, size, size);
    for (int f = 0; f < 6; f++) {
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, cube, mip);
        s.set("ViewProj", proj * views[f]);
        drawCube();
    }
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) fprintf(stderr, "cubemap FBO incomplete\n");
}

Environment loadEnvironment(const std::string& hdrPath) {
    Environment env;
    // ---- 1) read the HDR photo (equirectangular: longitude -> x, latitude -> y), float values ----
    int w, h, n;
    float* px = stbi_loadf(hdrPath.c_str(), &w, &h, &n, 3);
    if (!px) { fprintf(stderr, "Cannot load %s\n", hdrPath.c_str()); exit(1); }

    // ---- 2) take the sun OUT of the photo ----
    // The sun is a few pixels thousands of times brighter than the sky. Blurring it into the lighting maps
    // would give noise, and it would cast no shadow. So: every pixel brighter than a threshold gives its extra
    // energy to an analytic sun (direction + irradiance) that we draw with shadow mapping, and is clamped.
    // Same total energy, but now with shadows.
    const float limit = 40.0f;
    vec3 E(0.0f), D(0.0f);
    float maxLum = 0;
    for (int y = 0; y < h; y++) {
        float lat = 3.14159265f * (0.5f - (y + 0.5f) / h);                 // +90° (top row) .. -90°
        float dOmega = (2.0f * 3.14159265f / w) * (3.14159265f / h) * std::cos(lat); // pixel's solid angle
        for (int x = 0; x < w; x++) {
            vec3* c = (vec3*)(px + 3 * (y * w + x));
            float lum = dot(*c, vec3(0.2126f, 0.7152f, 0.0722f));
            maxLum = std::max(maxLum, lum);
            if (lum <= limit) continue;
            float lon = 2.0f * 3.14159265f * ((x + 0.5f) / w - 0.5f);
            vec3 dir(std::cos(lon) * std::cos(lat), std::sin(lat), std::sin(lon) * std::cos(lat)); // as in equirect.frag
            vec3 extra = *c * (1.0f - limit / lum);
            E += extra * dOmega;                              // irradiance = sum of radiance x solid angle
            D += dir * dot(extra, vec3(0.2126f, 0.7152f, 0.0722f)) * dOmega;
            *c -= extra;
        }
    }
    if (length(D) > 0) { env.sunDir = normalize(D); env.sunColor = E; }
    printf("sky %dx%d, brightest pixel %.0f, sun elevation %.1f deg, sun irradiance (%.1f %.1f %.1f)\n", w, h, maxLum,
           degrees(std::asin(env.sunDir.y)), E.x, E.y, E.z);

    GLuint equirect;
    glGenTextures(1, &equirect);
    glBindTexture(GL_TEXTURE_2D, equirect);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB16F, w, h, 0, GL_RGB, GL_FLOAT, px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    stbi_image_free(px);

    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS); // filter across cube face edges (no visible seams)
    glDisable(GL_DEPTH_TEST);
    GLuint fbo;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);

    // ---- 3) photo -> cubemap (6 square faces: even resolution everywhere, hardware filtering) ----
    const int skySize = 1024;
    env.sky = makeCube(skySize, true);
    Shader toCube("cube.vert", "equirect.frag");
    toCube.use();
    toCube.set("equirect", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, equirect);
    renderToCube(toCube, env.sky, skySize, 0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, env.sky);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP); // blurred copies, used by the convolutions below
    glDeleteTextures(1, &equirect);

    // ---- 4) diffuse: irradiance map (sum of the sky over each hemisphere, weighted by cos) ----
    env.irradiance = makeCube(32, false);
    Shader irr("cube.vert", "irradiance.frag");
    irr.use();
    irr.set("sky", 0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, env.sky); // (makeCube left the NEW texture bound: never read what you write)
    renderToCube(irr, env.irradiance, 32, 0);

    // ---- 5) specular: one blur level per roughness, stored in the mip levels ----
    env.prefilter = makeCube(256, true);
    Shader pre("cube.vert", "prefilter.frag");
    pre.use();
    pre.set("sky", 0);
    pre.set("skySize", float(skySize));
    glBindTexture(GL_TEXTURE_CUBE_MAP, env.sky);
    for (int mip = 0; mip < env.prefilterMips; mip++) {
        pre.set("roughness", float(mip) / (env.prefilterMips - 1));
        renderToCube(pre, env.prefilter, 256 >> mip, mip);
    }
    glBindTexture(GL_TEXTURE_CUBE_MAP, env.prefilter);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAX_LEVEL, env.prefilterMips - 1);

    // ---- 6) BRDF table (does not depend on the sky: could even be shipped as an image) ----
    glGenTextures(1, &env.brdfLut);
    glBindTexture(GL_TEXTURE_2D, env.brdfLut);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, 512, 512, 0, GL_RG, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, env.brdfLut, 0);
    glViewport(0, 0, 512, 512);
    Shader brdf("fullscreen.vert", "brdf.frag");
    brdf.use();
    drawFullscreen();

    if (getenv("STATS")) { // average light reaching a surface facing up / sideways / down
        std::vector<float> face(32 * 32 * 3);
        glBindTexture(GL_TEXTURE_CUBE_MAP, env.irradiance);
        for (int f : {2, 0, 4, 3}) {
            glGetTexImage(GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, 0, GL_RGB, GL_FLOAT, face.data());
            float* c = &face[(16 * 32 + 16) * 3];
            printf("  irradiance face %d: %.2f %.2f %.2f\n", f, c[0], c[1], c[2]);
        }
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    glEnable(GL_DEPTH_TEST);
    glFinish(); // wait for the GPU, so the loading time printed by main is honest
    return env;
}
