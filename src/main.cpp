#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include "camera.h"
#include "ibl.h"
#include "mesh.h"
#include "model.h"
#include "particles.h"
#include "post.h"
#include "scene.h"
#include "shadow.h"
#include "shader.h"
#include "texture.h"

using namespace glm;

static Camera cam;
static bool mouseCaptured = true; // TAB toggles between "look around" and "use the ImGui panel"
static double lastX, lastY;
static bool firstMouse = true;

static void cursorCallback(GLFWwindow*, double x, double y) { // TP 7: glfwSetCursorPosCallback
    if (firstMouse) { lastX = x; lastY = y; firstMouse = false; }
    if (mouseCaptured) cam.look(float(x - lastX), float(y - lastY));
    lastX = x; lastY = y;
}

static bool inOasis() { return glm::distance(cam.pos, OASIS) < 1000.0f; }

// ---------------- portals (phase 5) ----------------
// portalM[w] = world w's portal: portal space (doorway in the z = 0 plane, front = +Z) -> world space.
static mat4 portalM[2];

// Going through portal `from` = express the point in that portal's space, turn around (180° about Y: we walk IN
// through one front and OUT of the other front), and put it back in the world with the other portal's matrix.
static mat4 portalJump(int from) {
    return portalM[1 - from] * rotate(mat4(1), radians(180.0f), vec3(0, 1, 0)) * inverse(portalM[from]);
}

static void travel(int from) {   // move the camera through the portal: position AND looking direction
    mat4 X = portalJump(from);
    vec3 f = normalize(mat3(X) * cam.front());
    cam.pos = vec3(X * vec4(cam.pos, 1.0f));
    cam.yaw = degrees(atan2(f.z, f.x));
    cam.pitch = degrees(asin(f.y));
}

// Collisions, seen from above: the player is a circle of radius 0.25 m. Each obstacle that overlaps it pushes it
// out by the shortest way (so you slide along walls instead of stopping dead).
static void collide(vec3& p, const std::vector<Collider>& cs) {
    const float r = 0.25f;
    for (int pass = 0; pass < 2; pass++)            // a second pass fixes pushes into a neighbouring obstacle
        for (const Collider& c : cs) {
            vec2 q(p.x, p.z);
            if (c.r > 0) {                           // circle: push away from the centre
                vec2 d = q - c.c;
                float len = length(d);
                if (len < c.r + r) q = c.c + (len > 1e-5f ? d / len : vec2(1, 0)) * (c.r + r);
            } else {                                 // box: the closest point of the box decides the direction
                vec2 closest = clamp(q, c.lo, c.hi), d = q - closest;
                float len = length(d);
                if (len > 1e-5f && len < r) q = closest + d / len * r;
                else if (len <= 1e-5f) {             // the centre is inside: leave by the nearest side
                    vec2 toLo = q - c.lo, toHi = c.hi - q;
                    float m = std::min(std::min(toLo.x, toHi.x), std::min(toLo.y, toHi.y));
                    if (m == toLo.x) q.x = c.lo.x - r; else if (m == toHi.x) q.x = c.hi.x + r;
                    else if (m == toLo.y) q.y = c.lo.y - r; else q.y = c.hi.y + r;
                }
            }
            p.x = q.x; p.z = q.y;
        }
}

static bool insideDoor(vec3 p) { // is a point of the z = 0 plane inside the doorway outline?
    float d = sqrt(DOOR.R * DOOR.R - DOOR.a * DOOR.a);
    return (std::abs(p.x) < DOOR.a && p.y >= 0 && p.y <= DOOR.J) || length(vec2(p.x, p.y - DOOR.J - d)) < DOOR.R;
}

// Oblique near plane (E. Lengyel, 2005): turn the projection's NEAR clipping plane into any plane given in camera
// space (visible side = positive). Everything on the camera's side of that plane is clipped by the GPU for free.
static mat4 obliqueProjection(mat4 P, vec4 plane) {
    vec4 q((glm::sign(plane.x) + P[2][0]) / P[0][0], (glm::sign(plane.y) + P[2][1]) / P[1][1], -1.0f,
           (1.0f + P[2][2]) / P[3][2]);              // the far corner of the view volume, in camera space
    vec4 c = plane * (2.0f / dot(plane, q));
    P[0][2] = c.x; P[1][2] = c.y; P[2][2] = c.z + 1.0f; P[3][2] = c.w; // third row = plane - fourth row
    return P;
}

static bool flying = false;   // F: free-fly camera (debug, screenshots); otherwise we walk on the ground
static bool usePressed = false; // E was pressed this frame

static void keyCallback(GLFWwindow* w, int key, int, int action, int) { // TP 7: glfwSetKeyCallback
    if (action != GLFW_PRESS) return;
    if (key == GLFW_KEY_ESCAPE) glfwSetWindowShouldClose(w, GLFW_TRUE);
    if (key == GLFW_KEY_F) flying = !flying;
    if (key == GLFW_KEY_E) usePressed = true;
    if (key == GLFW_KEY_T) { // shortcut: appear 2 m in front of the other world's portal, facing away from it
        const mat4& M = portalM[!inOasis()];
        vec3 f = mat3(M) * vec3(0, 0, 1);
        cam.pos = vec3(M * vec4(0, 1.7f, 2.0f, 1));
        cam.yaw = degrees(atan2(f.z, f.x));
        cam.pitch = 0;
    }
    if (key == GLFW_KEY_TAB) {
        mouseCaptured = !mouseCaptured;
        glfwSetInputMode(w, GLFW_CURSOR, mouseCaptured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    }
}

static float walked = 0.0f;   // distance walked, drives the head bob

static void move(GLFWwindow* w, float dt) { // TP 7 Exemple 8, using real time so speed is FPS-independent
    if (!flying) {
        // walking: move in the horizontal plane only (looking up doesn't make you fly)
        vec3 f = normalize(vec3(cam.front().x, 0, cam.front().z)), r = cam.right();
        vec3 wish = f * float(glfwGetKey(w, GLFW_KEY_W) - glfwGetKey(w, GLFW_KEY_S))
                  + r * float(glfwGetKey(w, GLFW_KEY_D) - glfwGetKey(w, GLFW_KEY_A));
        if (length(wish) < 0.01f) return;
        float speed = glfwGetKey(w, GLFW_KEY_LEFT_SHIFT) ? 4.5f : 2.0f;  // m/s: run / walk
        cam.pos += normalize(wish) * speed * dt;
        walked += speed * dt;
        return;
    }
    float speed = (glfwGetKey(w, GLFW_KEY_LEFT_SHIFT) ? 8.0f : 3.0f) * dt;
    vec3 f = cam.front(), r = cam.right();
    if (glfwGetKey(w, GLFW_KEY_W)) cam.pos += speed * f;
    if (glfwGetKey(w, GLFW_KEY_S)) cam.pos -= speed * f;
    if (glfwGetKey(w, GLFW_KEY_D)) cam.pos += speed * r;
    if (glfwGetKey(w, GLFW_KEY_A)) cam.pos -= speed * r;
    if (glfwGetKey(w, GLFW_KEY_SPACE)) cam.pos.y += speed;
    if (glfwGetKey(w, GLFW_KEY_LEFT_CONTROL)) cam.pos.y -= speed;
}

static GLuint texWhite, texFlatNormal; // fallbacks when a material has no texture

static void drawMesh(const Shader& s, const Mesh& m, const mat4& model) {
    const Material& mat = m.material;
    s.set("Model", model);
    s.set("uvScale", mat.uvScale);
    s.set("baseColor", mat.baseColor);
    s.set("roughnessFactor", mat.roughness);
    s.set("metallicFactor", mat.metallic);
    s.set("emissive", mat.emissive);
    s.set("pattern", mat.pattern);
    // texture unit 0, 1, 2 = albedo, normal, arm (TP 8: glActiveTexture + glBindTexture)
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, mat.albedo ? mat.albedo : texWhite);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, mat.normal ? mat.normal : texFlatNormal);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, mat.arm ? mat.arm : texWhite);
    m.draw();
}

// Saves the current framebuffer to a PNG (used with --shot to check each phase without a screen capture).
static void screenshot(const char* path, int w, int h) {
    std::vector<unsigned char> px(w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    stbi_flip_vertically_on_write(1); // OpenGL rows start at the bottom
    stbi_write_png(path, w, h, 3, px.data(), w * 3);
}

int main(int argc, char** argv) {
    // --shot out.png [x y z yaw pitch [sunAzimuth]]: save a screenshot from a given camera pose, then quit
    const char* shotPath = argc > 2 && !strcmp(argv[1], "--shot") ? argv[2] : nullptr;
    if (shotPath && argc >= 8)
        cam = Camera{vec3(atof(argv[3]), atof(argv[4]), atof(argv[5])), float(atof(argv[6])), float(atof(argv[7]))};
    if (inOasis()) cam.pos.y += duneHeight(cam.pos.x - OASIS.x, cam.pos.z - OASIS.z); // oasis: y = height above the sand
    int frame = 0;
    flying = shotPath && !getenv("GROUND"); // screenshots: free camera, unless GROUND=1 (to test walking)
    if (!glfwInit()) { printf("Could not initialize glfw.\n"); return -1; }
    // macOS only gives a modern context if we ask for core + forward-compatible
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);

    GLFWwindow* window = glfwCreateWindow(1280, 720, "Qahwa w Tmar", nullptr, nullptr);
    if (!window) { glfwTerminate(); return -1; }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(shotPath ? 0 : 1); // vsync (off in shot mode, so the measured frame time is the real cost)
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) { printf("Could not initialize GLAD\n"); return -1; }
    printf("OpenGL %s | %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));

    glfwSetCursorPosCallback(window, cursorCallback);
    glfwSetKeyCallback(window, keyCallback);
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui_ImplGlfw_InitForOpenGL(window, true); // installed after ours: ImGui chains to our callbacks
    ImGui_ImplOpenGL3_Init("#version 410");

    glEnable(GL_DEPTH_TEST); // TP 5

    texWhite = solidTexture(255, 255, 255);
    texFlatNormal = solidTexture(128, 128, 255); // (0,0,1) once mapped from [0,1] to [-1,1]

    // two variants of each: "...Cut" can discard pixels (leaves), the normal one cannot (faster on Apple GPUs)
    Shader pbr("pbr.vert", "pbr.frag"), pbrCut("pbr.vert", "pbr.frag", "#define ALPHA_TEST\n");
    Shader depthOnly("shadow.vert", "shadow.frag"), depthCut("shadow.vert", "shadow.frag", "#define ALPHA_TEST\n");
    Shader post("fullscreen.vert", "post.frag"), fxaa("fullscreen.vert", "fxaa.frag");
    Shader skyShader("sky.vert", "sky.frag");
    HdrTarget hdr;
    // phase 7: post-processing passes (all draw a full-screen triangle)
    Shader ssaoShader("fullscreen.vert", "ssao.frag"), ssaoBlur("fullscreen.vert", "ssao_blur.frag");
    Shader bloomDown("fullscreen.vert", "bloom_down.frag"), bloomUp("fullscreen.vert", "bloom_up.frag");
    Shader godrays("fullscreen.vert", "godrays.frag");
    ColorTarget ssaoRaw, ssaoTex, rays, bloomMip[6], ldr;
    // SSAO test points: random, in a half-sphere (z >= 0), denser near the centre (close geometry matters most)
    std::vector<vec3> kernel;
    srand(7);
    for (int i = 0; i < 16; i++) {
        vec3 k = normalize(vec3(rand() / float(RAND_MAX) * 2 - 1, rand() / float(RAND_MAX) * 2 - 1, rand() / float(RAND_MAX)));
        float t = i / 16.0f;
        kernel.push_back(k * (rand() / float(RAND_MAX)) * (0.1f + 0.9f * t * t));
    }

    // loading screen: one frame with a message, so the window is never just black while assets load
    {
        int w, h;
        glfwGetFramebufferSize(window, &w, &h);
        glViewport(0, 0, w, h);
        glClearColor(0.12f, 0.09f, 0.07f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_NewFrame(); ImGui_ImplGlfw_NewFrame(); ImGui::NewFrame();
        ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x * 0.5f, ImGui::GetIO().DisplaySize.y * 0.5f), 0, ImVec2(0.5f, 0.5f));
        ImGui::Begin("loading", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize);
        ImGui::Text("Qahwa w Tmar - loading the Casbah...");
        ImGui::End();
        ImGui::Render(); ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
        glfwPollEvents();
    }
    double tLoad = glfwGetTime();
    Environment env = loadEnvironment(std::string(ROOT_DIR) + "assets/hdri/quarry_01.hdr");
    printf("sky + lighting maps took %.1f s\n", glfwGetTime() - tLoad);
    // Two worlds in the same coordinate space, 3 km apart. Each has its own shadow map (sized to its area)
    // and its own atmosphere. Only the world the player is in gets drawn.
    struct World {
        Scene scene;
        ShadowMap shadow;
        vec3 shadowCenter;
        float shadowHalf;       // the shadow map covers a square of 2 x shadowHalf metres
        bool courtyard;         // sky partly hidden (see skyVisibility in pbr.frag)
        float fog, haze;
    };
    World worlds[2] = {{buildCourtyard(), {}, vec3(0, 3, 0), 12.0f, true, 0.0f, 0.0f},
                       {buildOasis(), {}, OASIS + vec3(0, 4, 6), 45.0f, false, 0.0025f, 1.0f}};
    for (World& w : worlds) w.shadow.init();
    printf("loading took %.1f s\n", glfwGetTime() - tLoad);

    // The sun's height comes from the photo. Its compass direction can be changed: that turns the whole sky.
    float sunAzimuth = 250.0f;  // degrees; azimuth 270 = west
    if (shotPath && argc >= 9) sunAzimuth = float(atof(argv[8]));
    vec3 skyAmbient(0.25f, 0.3f, 0.4f), groundAmbient(0.15f, 0.1f, 0.07f);
    float lanternLevel = 0.0f, shadowSoftness = 1.5f, sunStrength = 1.0f, bounce = 1.6f;
    bool normalMaps = true, gammaOn = true, shadowsOn = true, fxaaOn = true, iblOn = true, skyOn = true;
    float exposure = 1.0f;
    bool ssaoOn = true, bloomOn = true, raysOn = true, sandOn = true;
    float ssaoRadius = 0.8f, ssaoStrength = 2.0f, bloomStrength = 0.04f, raysStrength = 0.15f;
    int debugView = shotPath && getenv("VIEW") ? atoi(getenv("VIEW")) : 0;
    if (shotPath && getenv("NOFX")) ssaoOn = bloomOn = raysOn = sandOn = false; // before/after screenshots
    if (shotPath && getenv("FX")) {   // only some effects, e.g. FX=ab: a = SSAO, b = bloom, r = god rays, s = sand
        std::string fx = getenv("FX");
        ssaoOn = fx.find('a') != std::string::npos; bloomOn = fx.find('b') != std::string::npos;
        raysOn = fx.find('r') != std::string::npos; sandOn = fx.find('s') != std::string::npos;
    }
    int toneMap = 2;
    Shader portalShader("portal.vert", "portal.frag");
    Mesh portalMesh = makePortalSurface(DOOR, 0.28f); // 28 cm deep: still fills the doorway while we walk through z = 0
    HdrTarget portalView;                             // the other world, as seen through the doorway
    float portalOpen[2] = {0, 0};
    bool portalsOn = true;
    for (int i = 0; i < 2; i++) portalM[i] = worlds[i].scene.portal;

    // ---- the basket of dates: an object that can be carried from one world to the other ----
    struct Item { std::vector<Object> parts; mat4 M; int world; bool carried = false; float bottom; } basket{
        worlds[1].scene.basket, worlds[1].scene.basketAt, 1, false, worlds[1].scene.basketBottom};
    const Scene& court = worlds[0].scene;
    Steam steam;
    steam.init();
    Sand sand;
    sand.init();
    float eventT = -1.0f;   // seconds since the dates reached the meida (-1 = not yet)
    float dusk = 0.0f;      // 0 = sunset light .. 1 = dusk (maghrib): sun and sky dimmed
    auto putDown = [&](int w, vec3 at, float angle) {   // stand the basket on a surface at `at`
        basket.M = translate(mat4(1), at - vec3(0, basket.bottom, 0)) * rotate(mat4(1), angle, vec3(0, 1, 0));
        basket.world = w;
        basket.carried = false;
        worlds[w].shadow.lastSun = vec3(0);             // it casts a shadow: redraw that world's shadow map
    };
    if (shotPath && getenv("STORY")) { putDown(0, court.basketSpot, 0.3f); eventT = float(atof(getenv("STORY"))); }

    // per-frame light, shared by both worlds
    mat3 envRot(1.0f);
    vec3 sunDir, sunColor;
    int fbw = 0, fbh = 0;

    // shadow map of a world (only redrawn when the sun has moved)
    // every object of world w (index wi), plus the basket if it is there, as (object, model matrix)
    auto forEachObject = [&](World& w, int wi, bool withCarried, auto fn) {
        for (const Object& o : w.scene.objects) fn(o, o.model);
        if (basket.world == wi && (withCarried || !basket.carried))
            for (const Object& o : basket.parts) fn(o, basket.M * o.model);
    };

    auto shadowPass = [&](World& w, int wi) {
        if (!w.shadow.begin(sunDir, w.shadowCenter, w.shadowHalf)) return;
        for (const Shader* sh : {&depthOnly, &depthCut}) {
            sh->use();
            sh->set("LightViewProj", w.shadow.lightViewProj);
            sh->set("albedoMap", 0);
            // the shadow map is cached: a basket in our hands (moving every frame) is left out of it
            forEachObject(w, wi, false, [&](const Object& o, const mat4& model) {
                if (o.mesh.material.alphaTest != (sh == &depthCut)) return; // each object in its variant
                sh->set("Model", model);
                sh->set("uvScale", o.mesh.material.uvScale);
                sh->set("pattern", o.mesh.material.pattern);
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, o.mesh.material.albedo ? o.mesh.material.albedo : texWhite);
                o.mesh.draw();
            });
        }
        w.shadow.end(fbw, fbh);
    };

    // draw world w seen by a camera (view, proj, eye position) into the framebuffer that is bound:
    // the same function draws our own view AND the view through the portal (from the virtual camera)
    auto drawWorld = [&](World& w, int wi, const mat4& view, const mat4& proj, vec3 eye) {
        const Scene& scene = w.scene;
        glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, w.shadow.depth);
        glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_CUBE_MAP, env.irradiance);
        glActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_CUBE_MAP, env.prefilter);
        glActiveTexture(GL_TEXTURE6); glBindTexture(GL_TEXTURE_2D, env.brdfLut);
        for (const Shader* sh : {&pbr, &pbrCut}) {
            sh->use();
            sh->set("ViewProj", proj * view);
            sh->set("viewPos", eye);
            sh->set("sunDir", sunDir);
            sh->set("sunColor", sunColor);
            sh->set("skyAmbient", skyAmbient);
            sh->set("groundAmbient", groundAmbient);
            sh->set("useNormalMap", normalMaps);
            sh->set("emissiveScale", lanternLevel);
            sh->set("numLights", int(scene.lights.size()));
            for (size_t i = 0; i < scene.lights.size(); i++) {
                std::string n = std::to_string(i);
                sh->set(("lightPos[" + n + "]").c_str(), scene.lights[i].pos);
                sh->set(("lightColor[" + n + "]").c_str(), scene.lights[i].color * lanternLevel);
            }
            sh->set("albedoMap", 0); sh->set("normalMap", 1); sh->set("armMap", 2); sh->set("shadowMap", 3);
            sh->set("LightViewProj", w.shadow.lightViewProj);
            sh->set("shadowsOn", shadowsOn);
            sh->set("shadowSoftness", shadowSoftness);
            sh->set("shadowOffset", 3.0f * w.shadowHalf / w.shadow.size); // 1.5 texels, in metres
            sh->set("iblOn", iblOn);
            sh->set("irradianceMap", 4); sh->set("prefilterMap", 5); sh->set("brdfLUT", 6);
            sh->set("prefilterMaxLod", float(env.prefilterMips - 1));
            sh->set("envRot", envRot);
            sh->set("bounce", bounce);
            sh->set("inCourtyard", w.courtyard);
            sh->set("fogDensity", w.fog);
            sh->set("skyScale", 1.0f - 0.65f * dusk);
            forEachObject(w, wi, true, [&](const Object& o, const mat4& model) {
                if (o.mesh.material.alphaTest == (sh == &pbrCut)) drawMesh(*sh, o.mesh, model);
            });
        }
        // sky last: it only fills the pixels nothing else covered (depth 1.0 passes with LEQUAL),
        // so its shader runs on as few pixels as possible
        if (skyOn) {
            glDepthFunc(GL_LEQUAL);
            skyShader.use();
            skyShader.set("ViewRotProj", proj * mat4(mat3(view)));  // rotation only: the sky never gets closer
            skyShader.set("sky", 0);
            skyShader.set("envRot", envRot);
            skyShader.set("sunDir", sunDir);
            skyShader.set("sunColor", sunColor);
            skyShader.set("skyScale", 1.0f - 0.65f * dusk);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_CUBE_MAP, env.sky);
            drawCube();
            glDepthFunc(GL_LESS);
        }
        // transparent things last, after everything opaque
        if (w.courtyard) {
            vec3 lanternLight = court.lights[0].color * lanternLevel;
            steam.draw(view, proj, eye, vec3(0.08f, 0.09f, 0.1f) * (1.0f - 0.65f * dusk) + lanternLight * 0.12f);
        } else if (sandOn) {   // dust lit by the sun and the sky, coloured like the sand it comes from
            sand.draw(view, proj, eye, vec3(0.85f, 0.62f, 0.42f) * (sunColor * 0.12f + vec3(0.25f, 0.3f, 0.38f)));
        }
    };

    double prev = glfwGetTime();
    while (!glfwWindowShouldClose(window)) {
        double now = glfwGetTime();
        float dt = float(now - prev); prev = now;
        glfwPollEvents();
        vec3 before = cam.pos;
        move(window, dt);
        if (shotPath && getenv("WALK")) cam.pos += cam.front() * float(atof(getenv("WALK"))) * (1.0f / 120); // test: walk forward

        int here = inOasis();
        if (!flying) {
            collide(cam.pos, worlds[here].scene.colliders);
            if (here == 1) {                            // stay on the 640 m dune field
                vec2 d(cam.pos.x - OASIS.x, cam.pos.z - OASIS.z);
                if (length(d) > 290.0f) { d *= 290.0f / length(d); cam.pos.x = OASIS.x + d.x; cam.pos.z = OASIS.z + d.y; }
            }
            // feet on the ground: flat floor in the house, the dune height in the desert; eyes 1.65 m above,
            // with a small head bob (2 steps per 1.4 m) so walking feels like walking
            float ground = here == 0 ? 0.0f : OASIS.y + duneHeight(cam.pos.x - OASIS.x, cam.pos.z - OASIS.z);
            cam.pos.y = ground + 1.65f + 0.02f * std::sin(walked * 4.5f);
        }

        // ---- walking through the doorway: the camera crossed the portal plane (z: + to -) inside the outline ----
        {
            mat4 inv = inverse(portalM[here]);
            vec3 p0 = vec3(inv * vec4(before, 1)), p1 = vec3(inv * vec4(cam.pos, 1));
            if (portalsOn && p0.z >= 0 && p1.z < 0 && insideDoor(mix(p0, p1, p0.z / (p0.z - p1.z)))) {
                travel(here);
                here = 1 - here;
                if (basket.carried) basket.world = here;  // what we carry comes with us
                printf("went through the portal -> %s\n", here ? "oasis" : "courtyard");
                portalOpen[here] = 1.0f;        // we are standing in the other doorway: it is open
            }
        }
        // a portal opens when the player comes near (within 6 m, in front of it) and closes behind them
        vec3 local = vec3(inverse(portalM[here]) * vec4(cam.pos, 1));
        for (int i = 0; i < 2; i++) {
            float target = (portalsOn && i == here && local.z > -0.3f && length(local - vec3(0, 1.5f, 0)) < 6.0f) ? 1.0f : 0.0f;
            portalOpen[i] += (target - portalOpen[i]) * std::min(1.0f, dt * 3.0f);
        }

        // ---- the basket: E picks it up when close and looked at; E again puts it down ----
        vec3 flatFront = normalize(vec3(cam.front().x, 0, cam.front().z));
        vec3 basketPos = vec3(basket.M[3]);
        vec3 toBasket = basketPos - cam.pos;
        bool canTake = !basket.carried && basket.world == here && length(vec2(toBasket.x, toBasket.z)) < 2.2f &&
                       dot(normalize(toBasket), cam.front()) > 0.75f;
        bool nearMeida = here == 0 && length(vec2(cam.pos.x - court.basketSpot.x, cam.pos.z - court.basketSpot.z)) < 2.5f;
        if (shotPath && getenv("CARRY") && !basket.carried && eventT < 0) { basket.carried = true; basket.world = here; } // test
        if (usePressed) {
            if (canTake) {
                basket.carried = true;
                worlds[here].shadow.lastSun = vec3(0);    // its shadow leaves with it
            } else if (basket.carried && nearMeida) {
                putDown(0, court.basketSpot, 0.3f);
                if (eventT < 0) eventT = 0;               // the dates are home: maghrib can come
            } else if (basket.carried) {
                vec3 at = cam.pos + flatFront * 0.9f;
                at.y = here == 0 ? 0.0f : OASIS.y + duneHeight(at.x - OASIS.x, at.z - OASIS.z);
                putDown(here, at, atan2(-flatFront.x, -flatFront.z));
            }
        }
        usePressed = false;
        if (basket.carried) { // held in front of us, low, a bit to the right, swaying with the steps
            vec3 r = cam.right();
            vec3 at = cam.pos + flatFront * 0.5f + r * 0.22f + vec3(0, -0.45f + 0.01f * std::sin(walked * 4.5f + 1.0f), 0);
            basket.M = mat4(vec4(r, 0), vec4(0, 1, 0, 0), vec4(-flatFront, 0), vec4(at, 1)) *
                       translate(mat4(1), vec3(0, -basket.bottom, 0));
        }

        // ---- the event: lanterns fade in, the light goes to dusk, the teapot steams ----
        if (eventT >= 0) {
            eventT += dt;
            if (eventT < 10.0f) {                         // after that the sliders are free again
                lanternLevel = smoothstep(1.0f, 5.0f, eventT);
                dusk = smoothstep(0.0f, 8.0f, eventT);
            }
        }
        steam.update(dt, court.steamFrom, eventT >= 0);
        {   // the sand moves around whoever looks at the oasis: us, or our virtual camera through the doorway
            vec3 sandEye = here == 1 ? cam.pos : vec3(portalJump(0) * vec4(cam.pos, 1));
            sand.update(dt, sandEye, vec2(2.2f, 0.9f), [](float x, float z) { return OASIS.y + duneHeight(x - OASIS.x, z - OASIS.z); });
        }

        glfwGetFramebufferSize(window, &fbw, &fbh); // in pixels (Retina screens: 2x the window size)
        if (fbw == 0 || fbh == 0) continue;         // minimised window
        hdr.resize(fbw, fbh);

        // the sky photo turned around the vertical axis so that the sun is at the chosen azimuth.
        // envRot: world direction -> photo direction (a rotation by the angle between the two azimuths)
        vec3 want(sin(radians(sunAzimuth)), 0, -cos(radians(sunAzimuth)));
        float turn = atan2(want.z, want.x) - atan2(env.sunDir.z, env.sunDir.x);
        envRot = mat3(rotate(mat4(1), turn, vec3(0, 1, 0)));
        sunDir = transpose(envRot) * env.sunDir;   // the inverse of a rotation is its transpose
        sunColor = env.sunColor * sunStrength * (1.0f - 0.8f * dusk);

        World& W = worlds[here];
        World& other = worlds[1 - here];
        mat4 view = cam.view(), proj = cam.proj(float(fbw) / fbh);

        glEnable(GL_DEPTH_TEST);
        // 1) shadow maps (cached)
        shadowPass(W, here);
        shadowPass(other, 1 - here);

        // 2) the view through the portal: the OTHER world seen from a virtual camera, which is our camera moved
        //    by the same jump as a traveller (portalJump). Only when the portal is open and we are in front of it.
        if (portalOpen[here] > 0.01f && local.z > -0.3f) {
            mat4 X = portalJump(here);
            mat4 vView = view * inverse(X);
            vec3 vEye = vec3(X * vec4(cam.pos, 1));
            // near plane = the other portal's plane: hides everything between the virtual camera and that doorway
            // (behind the gate in the oasis, or the house behind the wall)
            vec3 n = mat3(vView) * (mat3(portalM[1 - here]) * vec3(0, 0, 1));
            vec3 p = vec3(vView * portalM[1 - here] * vec4(0, 0, 0, 1));
            vec4 plane(n, -dot(n, p));
            mat4 vProj = plane.w < -0.05f ? obliqueProjection(proj, plane) : proj; // too close: plain near plane is enough

            // scissor: only the pixels the doorway covers on screen need the other world
            int x0 = 0, y0 = 0, x1 = fbw, y1 = fbh;
            float d = sqrt(DOOR.R * DOOR.R - DOOR.a * DOOR.a), top = DOOR.J + d + DOOR.R;
            vec2 lo(1e9f), hi(-1e9f);
            bool behind = false;
            for (int c = 0; c < 8; c++) {
                vec4 q = proj * view * portalM[here] * vec4(c & 1 ? DOOR.R : -DOOR.R, c & 2 ? top : 0.0f, c & 4 ? -0.28f : 0.0f, 1);
                if (q.w < 0.05f) { behind = true; break; }
                lo = min(lo, vec2(q) / q.w); hi = max(hi, vec2(q) / q.w);
            }
            if (!behind) {
                x0 = std::max(0, int((lo.x * 0.5f + 0.5f) * fbw) - 2); y0 = std::max(0, int((lo.y * 0.5f + 0.5f) * fbh) - 2);
                x1 = std::min(fbw, int((hi.x * 0.5f + 0.5f) * fbw) + 2); y1 = std::min(fbh, int((hi.y * 0.5f + 0.5f) * fbh) + 2);
            }
            if (x1 > x0 && y1 > y0) {
                portalView.resize(fbw, fbh);
                portalView.bind();
                glEnable(GL_SCISSOR_TEST);
                glScissor(x0, y0, x1 - x0, y1 - y0);
                glClearColor(0, 0, 0, 1);
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                drawWorld(other, 1 - here, vView, vProj, vEye);
                glDisable(GL_SCISSOR_TEST);
            }
        }

        // 3) our own world -> HDR framebuffer (linear light, float values), then the portal surface
        hdr.bind();
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        drawWorld(W, here, view, proj, cam.pos);
        if (portalsOn) {
            portalShader.use();
            portalShader.set("Model", portalM[here]);
            portalShader.set("ViewProj", proj * view);
            portalShader.set("otherWorld", 0);
            portalShader.set("screenSize", vec2(fbw, fbh));
            portalShader.set("open", portalOpen[here]);
            portalShader.set("time", float(now));
            portalShader.set("a", DOOR.a); portalShader.set("R", DOOR.R); portalShader.set("J", DOOR.J);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, portalView.color);
            portalMesh.draw();
        }

        glDisable(GL_DEPTH_TEST);
        // 4) SSAO at half resolution from the finished depth buffer, then a 4x4 blur that respects depth edges.
        //    (post.frag removes the occluded part of the ambient light, which the scene pass wrote separately)
        ssaoRaw.resize(fbw / 2, fbh / 2, GL_RG16F);
        ssaoTex.resize(fbw / 2, fbh / 2, GL_R8);
        if (ssaoOn) {
            ssaoRaw.bind();
            ssaoShader.use();
            ssaoShader.set("sceneDepth", 0);
            ssaoShader.set("proj", proj);
            ssaoShader.set("invProj", inverse(proj));
            ssaoShader.set("radius", ssaoRadius);
            ssaoShader.set("strength", ssaoStrength);
            for (int i = 0; i < 16; i++) ssaoShader.set(("kernel[" + std::to_string(i) + "]").c_str(), kernel[i]);
            glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, hdr.depth);
            drawFullscreen();
            ssaoTex.bind();
            ssaoBlur.use();
            ssaoBlur.set("ssaoRaw", 0);
            glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, ssaoRaw.tex);
            drawFullscreen();
        }
        // 5) bloom: shrink the HDR image down a mip chain, then blur it back up, adding the levels together
        for (int i = 0; i < 6; i++) bloomMip[i].resize(std::max(1, fbw >> (i + 1)), std::max(1, fbh >> (i + 1)), GL_R11F_G11F_B10F);
        if (bloomOn) {
            bloomDown.use();
            bloomDown.set("src", 0);
            glActiveTexture(GL_TEXTURE0);
            for (int i = 0; i < 6; i++) {
                bloomMip[i].bind();
                bloomDown.set("karis", i == 0);
                glBindTexture(GL_TEXTURE_2D, i == 0 ? hdr.color : bloomMip[i - 1].tex);
                drawFullscreen();
            }
            bloomUp.use();
            bloomUp.set("src", 0);
            bloomUp.set("filterRadius", 0.005f);
            glEnable(GL_BLEND);
            glBlendFunc(GL_ONE, GL_ONE);          // add onto the bigger mip
            for (int i = 5; i > 0; i--) {
                bloomMip[i - 1].bind();
                glBindTexture(GL_TEXTURE_2D, bloomMip[i].tex);
                drawFullscreen();
            }
            glDisable(GL_BLEND);
        }
        // 6) god rays, at quarter resolution (they are blurry anyway), only when the sun is in front of us
        rays.resize(fbw / 4, fbh / 4, GL_R11F_G11F_B10F);
        vec4 sunClip = proj * view * vec4(sunDir, 0.0f);   // w = 0: a direction, infinitely far (no translation)
        float facing = smoothstep(0.0f, 0.6f, dot(cam.front(), sunDir));
        vec3 raysColor(0.0f);
        if (raysOn && facing > 0.0f && sunClip.w > 0.0f) {
            vec2 sunUV = vec2(sunClip) / sunClip.w * 0.5f + 0.5f;
            rays.bind();
            godrays.use();
            godrays.set("sceneDepth", 0);
            godrays.set("sunUV", sunUV);
            godrays.set("aspect", float(fbw) / fbh);
            glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, hdr.depth);
            drawFullscreen();
            raysColor = sunColor * raysStrength * facing;
        }

        // 7) composite + tone map + gamma into an 8-bit image, then FXAA from it into the window (framebuffer 0)
        ldr.resize(fbw, fbh, GL_RGBA8);
        ldr.bind();
        post.use();
        post.set("exposure", exposure * (1.0f + 0.6f * dusk)); // the eye adapts a little as it gets darker
        post.set("toneMap", toneMap);
        post.set("gammaOn", gammaOn);
        post.set("hdrScene", 0);
        post.set("sceneDepth", 1);
        post.set("haze", W.haze);
        post.set("time", float(now));
        post.set("bloomTex", 2);
        post.set("bloomStrength", bloomOn ? bloomStrength : 0.0f);
        post.set("raysTex", 3);
        post.set("raysColor", raysColor);
        post.set("debugView", debugView);
        post.set("ssaoTex", 4);
        post.set("ambientTex", 5);
        glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D, ssaoOn ? ssaoTex.tex : texWhite);
        glActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_2D, hdr.ambient);
        glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, bloomMip[0].tex);
        glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, rays.tex);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, hdr.color);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, hdr.depth);
        drawFullscreen();
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, fbw, fbh);
        fxaa.use();
        fxaa.set("ldr", 0);
        fxaa.set("fxaaOn", fxaaOn && debugView == 0);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, ldr.tex);
        drawFullscreen();

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        {   // story line at the top, what E does at the bottom (drawn straight on the screen, no window)
            ImDrawList* dl = ImGui::GetForegroundDrawList();
            ImVec2 ds = ImGui::GetIO().DisplaySize;
            auto centred = [&](const char* t, float y, ImU32 col) {
                ImVec2 sz = ImGui::CalcTextSize(t);
                dl->AddText(ImVec2((ds.x - sz.x) / 2 + 1, y + 1), IM_COL32(0, 0, 0, 200), t);
                dl->AddText(ImVec2((ds.x - sz.x) / 2, y), col, t);
            };
            const char* story = eventT >= 0 ? "Qahwa w tmar. Merhba bikoum - the guests can come."
                              : basket.carried ? "Bring the dates home, to the meida."
                              : "The guests are coming... and there are no dates in the house.";
            centred(story, 20, IM_COL32(255, 230, 190, 255));
            const char* hint = canTake ? "E - take the dates" : basket.carried && nearMeida ? "E - put the dates by the meida"
                             : basket.carried ? "E - put the basket down" : nullptr;
            if (hint) centred(hint, ds.y - 60, IM_COL32(255, 255, 255, 255));
        }
        ImGui::Begin("Debug");
        ImGui::Text("%.0f FPS  (%.2f ms)", ImGui::GetIO().Framerate, 1000.0f / ImGui::GetIO().Framerate);
        ImGui::Text("pos %.1f %.1f %.1f", cam.pos.x, cam.pos.y, cam.pos.z);
        ImGui::Text("TAB: mouse | WASD + mouse, SHIFT run | E: take / put | F: fly (%s) | T: other world", flying ? "on" : "off");
        ImGui::SeparatorText("Light");
        ImGui::SliderFloat("sun azimuth (turns the sky)", &sunAzimuth, 0, 360);
        ImGui::SliderFloat("sun strength", &sunStrength, 0, 2);
        ImGui::Checkbox("image-based lighting", &iblOn);
        ImGui::SameLine();
        ImGui::Checkbox("sky", &skyOn);
        ImGui::SliderFloat("courtyard bounce light", &bounce, 0, 3);
        ImGui::SliderFloat("fog (oasis)", &worlds[1].fog, 0, 0.02f, "%.4f");
        ImGui::SliderFloat("heat haze (oasis)", &worlds[1].haze, 0, 3);
        if (!iblOn) {
            ImGui::ColorEdit3("sky ambient", &skyAmbient.x, ImGuiColorEditFlags_Float);
            ImGui::ColorEdit3("ground ambient", &groundAmbient.x, ImGuiColorEditFlags_Float);
        }
        ImGui::SliderFloat("lanterns", &lanternLevel, 0, 1);
        ImGui::Checkbox("shadows", &shadowsOn);
        ImGui::Checkbox("portals", &portalsOn);
        ImGui::SameLine();
        ImGui::Text("open: courtyard %.2f  oasis %.2f", portalOpen[0], portalOpen[1]);
        ImGui::SliderFloat("shadow softness", &shadowSoftness, 0.5f, 4.0f);
        ImGui::SeparatorText("Effects (phase 7)");
        ImGui::Checkbox("SSAO", &ssaoOn); ImGui::SameLine();
        ImGui::Checkbox("bloom", &bloomOn); ImGui::SameLine();
        ImGui::Checkbox("god rays", &raysOn); ImGui::SameLine();
        ImGui::Checkbox("blowing sand", &sandOn);
        ImGui::SliderFloat("SSAO radius (m)", &ssaoRadius, 0.1f, 2.0f);
        ImGui::SliderFloat("SSAO strength", &ssaoStrength, 0.5f, 4.0f);
        ImGui::SliderFloat("bloom amount", &bloomStrength, 0.0f, 0.2f);
        ImGui::SliderFloat("god rays amount", &raysStrength, 0.0f, 2.0f);
        ImGui::Combo("show", &debugView, "final image\0SSAO buffer\0bloom buffer\0god rays buffer\0");
        ImGui::SeparatorText("Compare techniques");
        ImGui::Checkbox("normal maps", &normalMaps);
        ImGui::Checkbox("gamma correction", &gammaOn);
        ImGui::Checkbox("FXAA anti-aliasing", &fxaaOn);
        ImGui::Combo("tone mapping", &toneMap, "none (clip)\0Reinhard\0ACES filmic\0");
        ImGui::SliderFloat("exposure", &exposure, 0.1f, 4.0f);
        ImGui::End();
        ImGui::Render();
        if (!shotPath) ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData()); // screenshots: image only

        if (GLenum e = glGetError()) printf("GL error 0x%x\n", e);
        if (shotPath) { // measure the average frame time over frames 60..120 (after loading), then save
            static double t60;
            if (++frame == 60) t60 = glfwGetTime();
            static int last = getenv("SHOT_FRAME") ? atoi(getenv("SHOT_FRAME")) : 120;
            if (frame == last) { printf("avg frame %.2f ms\n", (glfwGetTime() - t60) * 1000.0 / (last - 60)); screenshot(shotPath, fbw, fbh); break; }
        }
        glfwSwapBuffers(window);
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwTerminate();
    return 0;
}
