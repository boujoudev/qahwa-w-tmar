#include "scene.h"
#include "model.h"
#include "texture.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace glm;

static mat4 T(float x, float y, float z) { return translate(mat4(1), vec3(x, y, z)); }
static mat4 rotY(float deg) { return rotate(mat4(1), radians(deg), vec3(0, 1, 0)); }
static mat4 S(float s) { return scale(mat4(1), vec3(s)); }

// Frame of a doorway with the DOOR shape, panel width W, total height H, thickness T, front face at z = 0.
// Two jambs + the horseshoe arch panel (the panel's own opening is exactly the arch part of DOOR).
static std::vector<std::pair<Mesh, mat4>> doorFrame(float W, float H, float thick, float below = 0.0f) {
    float jambW = W / 2 - DOOR.a, archH = H - DOOR.J;
    Mesh jamb = makeBox({jambW, DOOR.J + below, thick});    // `below`: how far the jambs go under the ground
    return {{jamb, T(-(DOOR.a + jambW / 2), (DOOR.J - below) / 2, -thick / 2)},
            {jamb, T(DOOR.a + jambW / 2, (DOOR.J - below) / 2, -thick / 2)},
            {makeArchPanel(W, archH, thick, DOOR.a, DOOR.R), T(0, DOOR.J, -thick / 2)}};
}

// Collider of a box of the given size centred at M's origin (rotations of multiples of 90° only)
static Collider boxCollider(const mat4& M, vec3 size) {
    Collider c;
    c.lo = vec2(1e9f); c.hi = vec2(-1e9f);
    for (float sx : {-0.5f, 0.5f}) for (float sz : {-0.5f, 0.5f}) {
        vec3 p = vec3(M * vec4(sx * size.x, 0, sz * size.z, 1));
        c.lo = min(c.lo, vec2(p.x, p.z)); c.hi = max(c.hi, vec2(p.x, p.z));
    }
    return c;
}
static Collider circleCollider(vec3 p, float r) { Collider c; c.c = vec2(p.x, p.z); c.r = r; return c; }

// Static batching: every object that never moves is merged with the others that share its material
// into ONE mesh, with its vertices already transformed to world space. Hundreds of draw calls become
// a few dozen: much less work for the CPU and the driver. The GPU draws the same triangles.
static std::vector<Object> batchStatic(const std::vector<Object>& in) {
    std::vector<Object> out;
    std::vector<std::pair<Material, Mesh>> groups; // material -> merged CPU geometry
    for (const Object& o : in) {
        if (o.dynamic) { out.push_back(o); continue; }
        auto it = std::find_if(groups.begin(), groups.end(), [&](auto& g) { return sameMaterial(g.first, o.mesh.material); });
        if (it == groups.end()) { groups.push_back({o.mesh.material, Mesh()}); it = groups.end() - 1; }
        Mesh& m = it->second;
        mat3 nm = transpose(inverse(mat3(o.model)));
        unsigned base = (unsigned)m.verts.size();
        for (Vertex v : o.mesh.verts) {
            v.position = vec3(o.model * vec4(v.position, 1));
            v.normal = normalize(nm * v.normal);
            v.tangent = normalize(mat3(o.model) * v.tangent);
            m.verts.push_back(v);
        }
        for (unsigned i : o.mesh.indices) m.indices.push_back(base + i);
    }
    for (auto& [mat, m] : groups) {
        if (getenv("STATS")) printf("  %-28s %7zu verts %7zu tris\n", mat.name.c_str(), m.verts.size(), m.indices.size() / 3);
        Mesh gpu(m.verts, m.indices);
        gpu.material = mat;
        out.push_back({gpu, mat4(1)});
    }
    return out;
}

Scene buildCourtyard() {
    Scene sc;
    auto add = [&](const Mesh& m, const mat4& M) { sc.objects.push_back({m, M}); };
    auto addModel = [&](const Model& md, const mat4& M) { for (const Mesh& m : md.meshes) add(m, M); };
    auto withMat = [](Mesh m, const Material& mat) { m.material = mat; return m; };
    auto bottom = [](const Model& md) {                 // lowest point of a model (to stand it on the floor)
        float y = 1e9f;
        for (const Mesh& m : md.meshes) for (const Vertex& v : m.verts) y = std::min(y, v.position.y);
        return y;
    };

    // ---------------- materials ----------------
    Material stucco = loadMaterial("white_stucco", 0.5f);       // lime-washed walls (texture = 2 m)
    Material marbleFloor = loadMaterial("marble_01", 0.5f);
    Material zellige;                                           // fully procedural (shader pattern 1)
    zellige.uvScale = vec2(7.0f);                               // 1 uv unit = one ~14 cm tile
    zellige.pattern = 1;
    Material darkWood = loadMaterial("dark_wood", 0.5f);
    Material tableWood = loadMaterial("wood_table_worn", 1.0f);
    Material marble;                                            // plain polished marble (columns)
    marble.baseColor = {0.92f, 0.9f, 0.86f}; marble.roughness = 0.25f;
    Material brass;
    brass.baseColor = {1.0f, 0.76f, 0.42f}; brass.metallic = 1.0f; brass.roughness = 0.3f;
    Material water;
    water.baseColor = {0.03f, 0.06f, 0.07f}; water.roughness = 0.05f;
    Material rug;                                               // kilim pattern drawn in the shader
    rug.pattern = 2; rug.roughness = 0.95f;

    // ---------------- floors ----------------
    add(withMat(makePlane(14.6f, 14.6f), marbleFloor), mat4(1));       // galleries
    add(withMat(makePlane(8.0f, 8.0f), zellige), T(0, 0.003f, 0));      // patio (small lift: no z-fighting)

    // ---------------- arcades: 2 levels of columns + horseshoe arches ----------------
    // Twisted column: a cylinder whose radius ripples with 8 flutes that turn as they go up.
    auto twisted = [](float h) {
        return makeParametric(48, 32, [h](float u, float v) {
            float a = u * 2.0f * 3.14159265f, y = v * h;
            float r = 0.12f * (1.0f + 0.07f * std::cos(8.0f * a + y * 5.0f));
            return vec3(r * std::cos(a), y, r * std::sin(a));
        }, {0.75f, h});
    };
    struct Level { float y0, colH, panelH, R, a; };
    for (Level L : {Level{0.0f, 2.2f, 1.5f, 0.8f, 0.72f}, Level{3.8f, 1.8f, 1.3f, 0.78f, 0.70f}}) {
        Mesh panel = withMat(makeArchPanel(2.0f, L.panelH, 0.4f, L.a, L.R), stucco);
        Mesh shaft = withMat(twisted(L.colH - 0.45f), marble);
        Mesh base = withMat(makeBox({0.36f, 0.2f, 0.36f}), marble);
        Mesh capital = withMat(makeBox({0.44f, 0.25f, 0.44f}), marble);
        Mesh rail = withMat(makeBox({1.72f, 0.06f, 0.08f}), darkWood);
        Mesh baluster = withMat(makeBox({0.035f, 0.85f, 0.035f}), darkWood);
        float top = L.y0 + L.colH;
        for (int k = 0; k < 4; k++) {
            mat4 side = rotY(90.0f * k);                  // the same side, rotated 4 times around the patio
            for (int i = 0; i < 4; i++) {
                float x = -4.0f + 2.0f * i;               // column (corners counted once)
                add(base, side * T(x, L.y0 + 0.1f, 4));
                if (L.y0 == 0) sc.colliders.push_back(circleCollider(vec3(side * vec4(x, 0, 4, 1)), 0.2f));
                add(shaft, side * T(x, L.y0 + 0.2f, 4));
                add(capital, side * T(x, top - 0.125f, 4));
                add(panel, side * T(x + 1.0f, top, 4));  // arch between this column and the next
                if (L.y0 > 0) {                           // upper gallery: wooden balustrade in each bay
                    add(rail, side * T(x + 1.0f, L.y0 + 0.9f, 4));
                    add(rail, side * T(x + 1.0f, L.y0 + 0.05f, 4));
                    for (int j = 0; j < 11; j++) add(baluster, side * T(x + 0.3f + j * 0.14f, L.y0 + 0.47f, 4));
                }
            }
            // pier filling the corner above the corner column
            add(withMat(makeBox({0.4f, L.panelH, 0.4f}), stucco), side * T(-4, top + L.panelH / 2, 4));
        }
    }

    // ---------------- slabs, ceilings, walls ----------------
    // Ring-shaped parts are cut "pinwheel" style (each side owns one corner) so no two faces overlap.
    Mesh slab = withMat(makeBox({11.0f, 0.2f, 3.0f}), stucco);
    Mesh ceiling = withMat(makePlane(11.0f, 3.0f), darkWood);
    Mesh upperFloor = withMat(makePlane(11.0f, 3.0f), marbleFloor);
    Mesh wall = withMat(makeBox({14.6f, 7.6f, 0.3f}), stucco);
    Mesh dado = withMat(makeBox({14.0f, 1.2f, 0.02f}), zellige);         // zellige band on the lower wall
    Mesh door = withMat(makeBox({1.3f, 2.4f, 0.1f}), darkWood);
    Mesh shutter = withMat(makeBox({1.0f, 1.5f, 0.08f}), darkWood);
    Mesh parapet = withMat(makeBox({8.0f, 0.6f, 0.4f}), stucco);
    for (int k = 0; k < 4; k++) {
        mat4 side = rotY(90.0f * k);
        for (float y : {3.7f, 6.9f}) {
            add(slab, side * T(-1.5f, y, 5.5f));
            add(ceiling, side * T(-1.5f, y - 0.105f, 5.5f) * rotate(mat4(1), radians(180.0f), vec3(1, 0, 0)));
            if (y < 5) add(upperFloor, side * T(-1.5f, y + 0.102f, 5.5f));
        }
        if (k != 2) {                                      // the north wall is built below, with the portal doorway
            add(wall, side * T(0, 3.8f, 7.15f));
            sc.colliders.push_back(boxCollider(side * T(0, 3.8f, 7.15f), {14.6f, 7.6f, 0.3f}));
            add(dado, side * T(0, 0.6f, 6.99f));
        }
        add(parapet, side * T(-0.2f, 7.3f, 4));
        if (k != 2) add(door, side * T(0, 1.2f, 6.95f));   // north side (k = 2) keeps its wall free for the portal
        add(shutter, side * T(-3.0f, 4.9f, 6.97f));
        add(shutter, side * T(3.0f, 4.9f, 6.97f));
    }

    // ---------------- north wall, with the doorway of the portal ----------------
    // The portal is a horseshoe doorway 2.4 m wide cut through the wall (front face z = -7.0, facing the patio),
    // centred on x = 1: in the middle of an arch bay (not behind a column), straight ahead of the starting point.
    {
        const float W = 2.4f, H = 3.5f, x = 1.0f;
        float left = x - W / 2 + 7.3f, right = 7.3f - (x + W / 2);   // wall widths on each side of the doorway
        add(withMat(makeBox({left, 7.6f, 0.3f}), stucco), T(-7.3f + left / 2, 3.8f, -7.15f));
        add(withMat(makeBox({right, 7.6f, 0.3f}), stucco), T(7.3f - right / 2, 3.8f, -7.15f));
        add(withMat(makeBox({W, 7.6f - H, 0.3f}), stucco), T(x, (7.6f + H) / 2, -7.15f));
        for (auto& [m, M] : doorFrame(W, H, 0.3f)) add(withMat(m, stucco), T(x, 0, -7.0f) * M);
        float dl = x - W / 2 + 7.0f, dr = 7.0f - (x + W / 2);       // the zellige band stops at the doorway
        add(withMat(makeBox({dl, 1.2f, 0.02f}), zellige), T(-7.0f + dl / 2, 0.6f, -6.99f));
        add(withMat(makeBox({dr, 1.2f, 0.02f}), zellige), T(7.0f - dr / 2, 0.6f, -6.99f));
        sc.portal = T(x, 0, -7.0f);                     // portal space = the doorway, front towards the patio (+Z)
        float a = DOOR.a;                               // walls left and right of the opening (the jambs included)
        sc.colliders.push_back(boxCollider(T((-7.3f + x - a) / 2, 0, -7.15f), {x - a + 7.3f, 1, 0.3f}));
        sc.colliders.push_back(boxCollider(T((7.3f + x + a) / 2, 0, -7.15f), {7.3f - x - a, 1, 0.3f}));
    }

    // ---------------- fountain (surfaces of revolution) ----------------
    sc.colliders.push_back(circleCollider(vec3(0), 1.38f));
    add(withMat(makeLathe({{1.3f, 0}, {1.3f, 0.45f}, {1.38f, 0.48f}, {1.38f, 0.55f}, {1.18f, 0.55f},
                           {1.18f, 0.12f}, {0, 0.12f}}), zellige), mat4(1));
    add(withMat(makeLathe({{1.18f, 0.42f}, {0, 0.42f}}), water), mat4(1));
    add(withMat(makeLathe({{0.22f, 0.12f}, {0.14f, 0.25f}, {0.11f, 0.85f}, {0.16f, 0.92f}, {0.5f, 1.0f},
                           {0.52f, 1.06f}, {0.46f, 1.06f}, {0.4f, 1.0f}, {0, 0.98f}}), marble), mat4(1));
    add(withMat(makeLathe({{0.44f, 1.03f}, {0, 1.03f}}), water), mat4(1));
    add(withMat(makeLathe({{0.05f, 0.98f}, {0.03f, 1.2f}, {0.05f, 1.25f}, {0, 1.28f}}, 24), brass), mat4(1));

    // ---------------- the coffee corner (south gallery) ----------------
    vec3 meida(0, 0, 5.4f);
    sc.colliders.push_back(circleCollider(meida, 0.6f));
    sc.basketSpot = meida + vec3(0.8f, 0.004f, -0.25f);            // on the rug, beside the low table
    sc.steamFrom = meida + vec3(-0.347f, 0.34f / 0.7f + 0.16f, 0.061f) * 0.7f; // above the teapot's lid (tea set x 0.7)
    add(withMat(makePlane(2.6f, 1.8f), rug), T(meida.x, 0.004f, meida.z));
    add(withMat(makeLathe({{0, 0.32f}, {0.55f, 0.32f}, {0.57f, 0.30f}, {0.55f, 0.27f}, {0.32f, 0.26f},
                           {0.28f, 0.12f}, {0.36f, 0.0f}, {0, 0}}), tableWood), T(meida.x, 0.005f, meida.z));
    add(withMat(makeLathe({{0, 0.005f}, {0.42f, 0.005f}, {0.45f, 0.035f}, {0.44f, 0.04f}, {0.41f, 0.012f},
                           {0, 0.012f}}), brass), T(meida.x, 0.325f, meida.z));
    addModel(Model("models/tea_set_01/tea_set_01.gltf"), T(meida.x, 0.34f, meida.z) * S(0.7f));
    Model pillows("models/throw_pillows_01/throw_pillows_01.gltf");
    float lift = -bottom(pillows);                      // the model is centred on its middle
    addModel(pillows, T(meida.x - 0.6f, lift, 6.65f) * rotY(180));
    addModel(pillows, T(meida.x + 0.7f, lift, 6.65f) * rotY(170));

    // ---------------- decoration ----------------
    Model plant("models/potted_plant_02/potted_plant_02.gltf");
    for (int k = 0; k < 4; k++) {
        addModel(plant, rotY(90.0f * k) * T(3.2f, 0.1f, 3.2f) * rotY(37.0f * k) * S(1.3f));
        sc.colliders.push_back(circleCollider(vec3(rotY(90.0f * k) * vec4(3.2f, 0, 3.2f, 1)), 0.35f));
    }
    for (vec3 v : {vec3(-6.4f, 0, -6.5f), vec3(6.5f, 0, 6.5f), vec3(6.6f, 0, -6.4f)}) sc.colliders.push_back(circleCollider(v, 0.3f));
    Model brassVase("models/brass_vase_01/brass_vase_01.gltf"), vase("models/ceramic_vase_01/ceramic_vase_01.gltf");
    addModel(brassVase, T(-6.5f, 0, -6.5f));
    addModel(vase, T(-6.3f, 0, -6.6f) * S(1.2f));
    addModel(brassVase, T(6.5f, 0, 6.5f));
    addModel(vase, T(6.6f, 0, -6.4f));

    // ---------------- lanterns: hang from the ground-gallery ceiling, one per side ----------------
    Model lantern("models/lantern_chandelier_01/lantern_chandelier_01.gltf");
    for (Mesh& m : lantern.meshes) {
        if (m.material.name.find("_lamp") != std::string::npos) m.material.emissive = {12.0f, 7.0f, 3.0f};
        if (m.material.name.find("_glass") != std::string::npos) m.material.emissive = {1.6f, 0.9f, 0.35f};
    }
    for (int k = 0; k < 4; k++) {
        mat4 M = rotY(90.0f * k) * T(0, 3.595f, 5.5f);
        addModel(lantern, M);
        sc.lights.push_back({vec3(M * vec4(0, -0.55f, 0, 1)), vec3(6.0f, 3.4f, 1.4f)});
    }
    size_t before = sc.objects.size();
    sc.objects = batchStatic(sc.objects);
    printf("batching: %zu objects -> %zu draw calls\n", before, sc.objects.size());
    return sc;
}

// =====================================================================================================
// The oasis near Biskra
// =====================================================================================================

// ---------------- noise, for the dunes ----------------
static float hash(int x, int z) {                       // integer coordinates -> pseudo-random 0..1
    unsigned h = unsigned(x) * 374761393u + unsigned(z) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return float(h ^ (h >> 16)) / 4294967295.0f;
}
// value noise: a random height at each integer grid point, smoothly interpolated in between
static float noise(float x, float z) {
    int ix = int(std::floor(x)), iz = int(std::floor(z));
    float fx = x - ix, fz = z - iz;
    fx = fx * fx * (3 - 2 * fx);                        // smoothstep: no visible grid creases
    fz = fz * fz * (3 - 2 * fz);
    return mix(mix(hash(ix, iz), hash(ix + 1, iz), fx), mix(hash(ix, iz + 1), hash(ix + 1, iz + 1), fx), fz);
}
// fractal Brownian motion: big shapes + smaller and smaller details (each octave: 2x frequency, 1/2 amplitude)
static float fbm(float x, float z, int octaves) {
    float sum = 0, amp = 0.5f, norm = 0;
    for (int i = 0; i < octaves; i++) { sum += amp * noise(x, z); norm += amp; x *= 2.03f; z *= 2.03f; amp *= 0.5f; }
    return sum / norm;
}

float duneHeight(float x, float z) {
    // Transverse dunes: the wind (along +z) builds crests across its path. Each dune has a long gentle slope
    // facing the wind and a short steep "slip face" behind the crest, where sand avalanches at ~32°.
    // Domain warping (shifting z by noise) makes the crests meander instead of being straight lines.
    float warp = 30 * fbm(x * 0.006f, z * 0.006f, 3) + 10 * fbm(x * 0.02f, z * 0.02f + 7, 2);
    float p = (z + warp) / 70.0f + 0.15f * std::sin(x * 0.02f);         // 70 m from one crest to the next
    float t = p - std::floor(p);                                         // where we are inside one dune, 0..1
    float profile = t < 0.72f ? smoothstep(0.0f, 0.72f, t) : 1 - (t - 0.72f) / 0.28f; // slow rise, steep drop
    float height = 4 + 8 * fbm(x * 0.008f, std::floor(p) * 3.1f, 2);   // every dune a different size
    float h = height * profile + 10 * fbm(x * 0.003f + 5, z * 0.003f + 5, 2);
    float d = std::sqrt(x * x + z * z);
    float floor_ = 0.4f + 0.6f * fbm(x * 0.05f, z * 0.05f, 2);          // the oasis floor: almost flat
    h = mix(floor_, h, smoothstep(28.0f, 90.0f, d));
    return h - 0.9f * (1 - smoothstep(5.0f, 10.0f, d));                  // the hollow of the pool
}

Scene buildOasis() {
    Scene sc;
    auto add = [&](const Mesh& m, const mat4& M) { sc.objects.push_back({m, M}); };
    auto withMat = [](Mesh m, const Material& mat) { m.material = mat; return m; };
    unsigned seed = 12345u;
    auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return float(seed >> 8) / 16777216.0f; }; // 0..1
    mat4 O = translate(mat4(1), OASIS);                                  // everything here is built around OASIS

    // ---------------- materials ----------------
    Material sand = loadMaterial("dense_sand", 0.5f);
    sand.baseColor = {1.25f, 0.92f, 0.66f};             // warmer: Saharan sand is orange-gold
    sand.pattern = 4;                                    // + wind ripples drawn in the shader
    Material bark = loadMaterial("palm_tree_bark", 1.0f);
    bark.baseColor = {0.8f, 0.6f, 0.42f};               // the texture is a grey (coconut) bark: tint it brown
    Material leaf;                                       // frond: shape of the leaflets cut out in the shader
    leaf.pattern = 3; leaf.alphaTest = true;
    leaf.baseColor = {0.08f, 0.14f, 0.04f}; leaf.roughness = 0.75f;
    Material date;                                       // Deglet Nour: amber-brown, a little glossy
    date.baseColor = {0.30f, 0.11f, 0.025f}; date.roughness = 0.35f;
    Material stalk;
    stalk.baseColor = {0.45f, 0.27f, 0.06f}; stalk.roughness = 0.7f;
    Material water;
    water.baseColor = {0.02f, 0.05f, 0.05f}; water.roughness = 0.03f;

    // ---------------- dunes: a 640 m heightmap, 2 m between vertices ----------------
    const float size = 640.0f;
    add(withMat(makeParametric(320, 320, [&](float u, float v) {
        float x = (u - 0.5f) * size, z = (v - 0.5f) * size;
        return vec3(x, duneHeight(x, z), z);
    }, {size, size}), sand), O);

    // ---------------- the pool (water fills the hollow; the edges hide below the sand) ----------------
    add(withMat(makeLathe({{10.0f, -0.25f}, {0, -0.25f}}), water), O);
    sc.colliders.push_back(circleCollider(OASIS, 8.0f));          // don't walk into the pool

    // ---------------- date palms (Phoenix dactylifera), modelled in code ----------------
    Mesh dateMesh = withMat(makeSphere(1.0f, 8, 6), date);
    Mesh stalkMesh = withMat(makeBox({1, 1, 1}), stalk);
    auto palm = [&](vec2 at, float H) {
        vec3 base(at.x, duneHeight(at.x, at.y) - 0.2f, at.y);
        sc.colliders.push_back(circleCollider(OASIS + base, 0.32f));
        float lean = 0.6f + 1.2f * rnd(), ang = 6.2832f * rnd();
        vec3 leanDir(std::cos(ang), 0, std::sin(ang));
        auto axis = [=](float v) { return base + leanDir * (lean * v * v) + vec3(0, H * v, 0); }; // curved trunk
        // trunk: a tube around the curved axis; old leaf bases every 18 cm make rings; wider at the roots
        add(withMat(makeParametric(16, 48, [=](float u, float v) {
            float a = u * 6.2832f;
            float r = 0.2f * (1 - 0.2f * v) + 0.25f * std::pow(1 - v, 14.0f)
                    + 0.02f * std::abs(std::sin(v * H * 3.14159f / 0.18f));
            return axis(v) + vec3(r * std::cos(a), 0, r * std::sin(a));
        }, {1.2f, H}), bark), O);

        // crown: ~22 fronds. Successive leaves turn by the golden angle (137.5°) so they never line up
        // (phyllotaxis); the young ones point up, the old ones droop.
        vec3 top = axis(1.0f);
        float turn = 6.2832f * rnd();
        for (int i = 0; i < 22; i++) {
            float az = turn + i * 2.39996f, e = radians(60.0f - 80.0f * i / 21.0f), L = 3.4f + 0.8f * rnd();
            vec3 d(std::cos(az) * std::cos(e), std::sin(e), std::sin(az) * std::cos(e));
            vec3 side = normalize(cross(d, vec3(0, 1, 0)));
            add(withMat(makeParametric(24, 2, [=](float u, float v) {
                float s = u * L;
                vec3 p = top + d * s - vec3(0, 0.11f * s * s, 0);              // gravity bends the frond
                float w = 0.65f * std::sin(3.14159f * std::pow(u, 0.6f)) * std::min(u / 0.15f, 1.0f);
                float x = 2 * v - 1;                                             // -1 .. 1 across the frond
                return p + side * (w * x) - vec3(0, 0.2f * w * std::abs(x), 0);  // folded in a V
            }, {1, 1}), leaf), O);
        }

        // bunches of dates hanging under the crown: strands (stalks) carrying the fruits
        for (int b = 0; b < 3; b++) {
            float ba = turn + b * 2.1f;
            vec3 c = top + vec3(std::cos(ba) * 0.45f, -0.35f, std::sin(ba) * 0.45f);
            for (int s = 0; s < 14; s++) {
                float sa = s * 2.4f, sr = 0.03f + 0.13f * rnd(), len = 0.45f + 0.3f * rnd();
                vec3 sp = c + vec3(std::cos(sa) * sr, 0, std::sin(sa) * sr);
                add(stalkMesh, O * translate(mat4(1), sp - vec3(0, len / 2, 0)) * scale(mat4(1), vec3(0.01f, len, 0.01f)));
                for (int k = 0; k < 6; k++) {
                    float da = 6.2832f * rnd();
                    vec3 dp = sp + vec3(std::cos(da) * 0.025f, -0.08f - k * len / 6.5f, std::sin(da) * 0.025f);
                    add(dateMesh, O * translate(mat4(1), dp) * rotate(mat4(1), 0.4f * rnd(), vec3(1, 0, 0))
                                    * scale(mat4(1), vec3(0.014f, 0.022f, 0.014f)));
                }
            }
        }
    };
    palm({4.0f, 19.0f}, 8.5f);                                     // the one by the basket
    for (int i = 0; i < 15; i++) {                                 // a ring around the pool
        float a = 6.2832f * (i + 0.5f * rnd()) / 15, r = 11.0f + 9.0f * rnd();
        if (std::abs(a - 1.57f) < 0.25f) continue;                 // keep the view from the arrival point open
        palm({std::cos(a) * r, std::sin(a) * r}, 7.0f + 5.0f * rnd());
    }
    for (int i = 0; i < 8; i++) {                                  // a few more further out
        float a = 6.2832f * rnd(), r = 26.0f + 16.0f * rnd();
        palm({std::cos(a) * r, std::sin(a) * r}, 8.0f + 5.0f * rnd());
    }

    // ---------------- the gate: a free-standing horseshoe doorway in rammed earth (toub), the other portal ----------------
    {
        Material earth = loadMaterial("white_stucco", 0.5f);
        earth.baseColor = {0.8f, 0.5f, 0.3f};
        vec2 at(0.0f, 26.0f);
        // front faces the pool (-Z in the world): the traveller walks out of it towards the palms
        mat4 G = O * translate(mat4(1), vec3(at.x, duneHeight(at.x, at.y), at.y)) * rotate(mat4(1), 3.14159265f, vec3(0, 1, 0));
        for (auto& [m, M] : doorFrame(2.6f, 3.6f, 0.5f, 0.6f)) add(withMat(m, earth), G * M);  // jambs sunk 60 cm into the sand
        float jambW = 1.3f - DOOR.a;
        for (float sx : {-1.0f, 1.0f}) sc.colliders.push_back(boxCollider(G * T(sx * (DOOR.a + jambW / 2), 0, -0.25f), {jambW, 1, 0.5f}));
        sc.portal = G;
    }

    // ---------------- the basket of dates (dynamic: the player will carry it in phase 6) ----------------
    Model basketModel("models/wicker_basket_01/wicker_basket_01.gltf");
    vec3 lo(1e9f), hi(-1e9f);
    for (const Mesh& m : basketModel.meshes) for (const Vertex& v : m.verts) { lo = min(lo, v.position); hi = max(hi, v.position); }
    vec2 bxz(2.6f, 20.5f);
    mat4 B = O * translate(mat4(1), vec3(bxz.x, duneHeight(bxz.x, bxz.y) - lo.y, bxz.y)) * rotate(mat4(1), 0.5f, vec3(0, 1, 0));
    for (const Mesh& m : basketModel.meshes) sc.basket.push_back({m, mat4(1), true});
    std::vector<Object> fill;                                      // a heap of dates filling the basket
    float R = 0.42f * std::min(hi.x - lo.x, hi.z - lo.z);
    for (int i = 0; i < 160; i++) {
        float a = 6.2832f * rnd(), r = R * std::sqrt(rnd());
        vec3 p((lo.x + hi.x) / 2 + r * std::cos(a), hi.y - 0.035f + 0.05f * (1 - r / R) * rnd(), (lo.z + hi.z) / 2 + r * std::sin(a));
        fill.push_back({dateMesh, translate(mat4(1), p) * rotate(mat4(1), 6.0f * rnd(), normalize(vec3(rnd(), rnd(), rnd()) + 0.01f))
                                  * scale(mat4(1), vec3(0.014f, 0.022f, 0.014f))});
    }
    for (Object& o : batchStatic(fill)) { o.dynamic = true; sc.basket.push_back(o); }
    sc.basketAt = B;
    sc.basketBottom = lo.y;
    printf("basket %.2f x %.2f x %.2f m\n", hi.x - lo.x, hi.y - lo.y, hi.z - lo.z);

    size_t before = sc.objects.size();
    sc.objects = batchStatic(sc.objects);
    printf("oasis batching: %zu objects -> %zu draw calls\n", before, sc.objects.size());
    return sc;
}
