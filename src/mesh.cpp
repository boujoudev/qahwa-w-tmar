#include "mesh.h"
#include <algorithm>
#include <cmath>
#include <cstddef>

bool sameMaterial(const Material& a, const Material& b) {
    return a.albedo == b.albedo && a.normal == b.normal && a.arm == b.arm && a.baseColor == b.baseColor &&
           a.roughness == b.roughness && a.metallic == b.metallic && a.uvScale == b.uvScale &&
           a.emissive == b.emissive && a.alphaTest == b.alphaTest && a.pattern == b.pattern;
}

Mesh::Mesh(const std::vector<Vertex>& v, const std::vector<unsigned>& idx) : count((GLsizei)idx.size()), verts(v), indices(idx) {
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);

    glGenBuffers(1, &vbo);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(Vertex), v.data(), GL_STATIC_DRAW);

    glGenBuffers(1, &ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * sizeof(unsigned), idx.data(), GL_STATIC_DRAW);

    // attribute locations 0..3 match "layout(location = N)" in the vertex shader
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, position));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, normal));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, uv));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, tangent));

    glBindVertexArray(0); // unbind the VAO first, so it keeps its IBO binding
}

// One flat quad: 4 corners sharing a normal/tangent. uv goes 0..1 along each side.
static void addQuad(std::vector<Vertex>& v, std::vector<unsigned>& idx,
                    glm::vec3 center, glm::vec3 right, glm::vec3 up, glm::vec2 uvSize) {
    glm::vec3 n = glm::normalize(glm::cross(right, up)), t = glm::normalize(right);
    unsigned base = (unsigned)v.size();
    v.push_back({center - right - up, n, {0, 0}, t});
    v.push_back({center + right - up, n, {uvSize.x, 0}, t});
    v.push_back({center + right + up, n, {uvSize.x, uvSize.y}, t});
    v.push_back({center - right + up, n, {0, uvSize.y}, t});
    for (unsigned i : {0u, 1u, 2u, 0u, 2u, 3u}) idx.push_back(base + i);
}

Mesh makePlane(float w, float d) {
    std::vector<Vertex> v; std::vector<unsigned> idx;
    // right = +X, up = -Z  -> normal = +Y (faces the sky). uv in metres so textures tile at real size.
    addQuad(v, idx, {0, 0, 0}, {w / 2, 0, 0}, {0, 0, -d / 2}, {w, d});
    return Mesh(v, idx);
}

Mesh makeBox(glm::vec3 s) {
    std::vector<Vertex> v; std::vector<unsigned> idx;
    glm::vec3 h = s * 0.5f;
    addQuad(v, idx, {0, 0, h.z}, {h.x, 0, 0}, {0, h.y, 0}, {s.x, s.y});   // front  +Z
    addQuad(v, idx, {0, 0, -h.z}, {-h.x, 0, 0}, {0, h.y, 0}, {s.x, s.y}); // back   -Z
    addQuad(v, idx, {h.x, 0, 0}, {0, 0, -h.z}, {0, h.y, 0}, {s.z, s.y});  // right  +X
    addQuad(v, idx, {-h.x, 0, 0}, {0, 0, h.z}, {0, h.y, 0}, {s.z, s.y});  // left   -X
    addQuad(v, idx, {0, h.y, 0}, {h.x, 0, 0}, {0, 0, -h.z}, {s.x, s.z});  // top    +Y
    addQuad(v, idx, {0, -h.y, 0}, {h.x, 0, 0}, {0, 0, h.z}, {s.x, s.z});  // bottom -Y
    return Mesh(v, idx);
}

// UV sphere: rings of latitude (theta, 0..PI) x segments of longitude (phi, 0..2PI).
Mesh makeSphere(float r, int seg, int rings) {
    std::vector<Vertex> v; std::vector<unsigned> idx;
    for (int y = 0; y <= rings; y++)
        for (int x = 0; x <= seg; x++) {
            float u = float(x) / seg, t = float(y) / rings;
            float phi = u * 2.0f * 3.14159265f, theta = t * 3.14159265f;
            glm::vec3 n(std::sin(theta) * std::cos(phi), std::cos(theta), std::sin(theta) * std::sin(phi));
            glm::vec3 tan(-std::sin(phi), 0, std::cos(phi)); // direction of increasing u (around the sphere)
            v.push_back({n * r, n, {u * 2.0f, t}, tan});      // u*2: texture not stretched 2:1
        }
    for (int y = 0; y < rings; y++)
        for (int x = 0; x < seg; x++) {
            unsigned a = y * (seg + 1) + x, b = a + seg + 1;
            for (unsigned i : {a, a + 1, b, a + 1, b + 1, b}) idx.push_back(i);
        }
    return Mesh(v, idx);
}

Mesh makeParametric(int nu, int nv, const std::function<glm::vec3(float, float)>& P, glm::vec2 uvSize) {
    std::vector<Vertex> v; std::vector<unsigned> idx;
    const float e = 1e-3f;
    for (int j = 0; j <= nv; j++)
        for (int i = 0; i <= nu; i++) {
            float u = float(i) / nu, w = float(j) / nv;
            glm::vec3 p = P(u, w);
            // central differences, clamped at the borders
            glm::vec3 du = P(std::min(u + e, 1.0f), w) - P(std::max(u - e, 0.0f), w);
            glm::vec3 dv = P(u, std::min(w + e, 1.0f)) - P(u, std::max(w - e, 0.0f));
            glm::vec3 n = glm::cross(dv, du);
            n = glm::length(n) > 1e-12f ? glm::normalize(n) : glm::vec3(0, 1, 0); // degenerate point (pole)
            glm::vec3 t = glm::length(du) > 1e-12f ? glm::normalize(du) : glm::vec3(1, 0, 0);
            v.push_back({p, n, {u * uvSize.x, w * uvSize.y}, t});
        }
    for (int j = 0; j < nv; j++)
        for (int i = 0; i < nu; i++) {
            unsigned a = j * (nu + 1) + i, b = a + nu + 1;
            for (unsigned k : {a, a + 1, b, a + 1, b + 1, b}) idx.push_back(k);
        }
    return Mesh(v, idx);
}

Mesh makeLathe(const std::vector<glm::vec2>& prof, int segments) {
    // arc length along the profile -> v coordinate, so the texture is not stretched
    std::vector<float> len(prof.size(), 0.0f);
    for (size_t i = 1; i < prof.size(); i++) len[i] = len[i - 1] + glm::distance(prof[i], prof[i - 1]);
    float total = len.back(), maxR = 0;
    for (auto& p : prof) maxR = std::max(maxR, p.x);
    auto P = [&](float u, float v) {
        float s = v * total;
        size_t k = 1;
        while (k < prof.size() - 1 && len[k] < s) k++;
        float t = (s - len[k - 1]) / std::max(len[k] - len[k - 1], 1e-6f);
        glm::vec2 q = glm::mix(prof[k - 1], prof[k], glm::clamp(t, 0.0f, 1.0f));
        float a = u * 2.0f * 3.14159265f;
        return glm::vec3(q.x * std::cos(a), q.y, q.x * std::sin(a));
    };
    // several samples per profile segment so the sharp corners of the profile stay sharp enough
    return makeParametric(segments, int(prof.size()) * 6, P, {2.0f * 3.14159265f * maxR, total});
}

Mesh makeArchPanel(float W, float H, float T, float a, float R) {
    std::vector<Vertex> v; std::vector<unsigned> idx;
    const float PI = 3.14159265f;
    float d = std::sqrt(R * R - a * a);            // arch centre height: the circle passes through (±a, 0)
    glm::vec2 c(0, d);
    float aStart = std::atan2(-d, a);              // right foot of the arch (below the centre: horseshoe)
    float aEnd = PI - aStart;                      // left foot
    // sample angles + the two top corners exactly, so the outer outline keeps its corners
    std::vector<float> ang;
    for (int i = 0; i <= 48; i++) ang.push_back(aStart + (aEnd - aStart) * i / 48.0f);
    ang.push_back(std::atan2(H - d, W / 2));
    ang.push_back(std::atan2(H - d, -W / 2));
    std::sort(ang.begin(), ang.end());

    std::vector<glm::vec2> in, out;
    for (float t : ang) {
        glm::vec2 dir(std::cos(t), std::sin(t));
        glm::vec2 p = c + R * dir;
        glm::vec2 o;
        if (dir.y < 0) o = {dir.x > 0 ? W / 2 : -W / 2, p.y};            // below the centre: straight out sideways
        else o = c + dir * std::min(W / 2 / std::max(std::abs(dir.x), 1e-6f), (H - d) / std::max(dir.y, 1e-6f));
        in.push_back(p); out.push_back(o);
    }
    // front (+Z) and back (-Z) faces: a strip between the opening outline and the outer rectangle
    for (int side = 0; side < 2; side++) {
        float z = side == 0 ? T / 2 : -T / 2;
        glm::vec3 n(0, 0, side == 0 ? 1 : -1), tan(side == 0 ? 1 : -1, 0, 0);
        for (size_t i = 0; i + 1 < in.size(); i++) {
            unsigned b = (unsigned)v.size();
            for (glm::vec2 q : {in[i], out[i], out[i + 1], in[i + 1]}) v.push_back({{q.x, q.y, z}, n, q, tan});
            if (side == 0) for (unsigned k : {0u, 2u, 1u, 0u, 3u, 2u}) idx.push_back(b + k);
            else for (unsigned k : {0u, 1u, 2u, 0u, 2u, 3u}) idx.push_back(b + k);
        }
    }
    // intrados: the curved inner surface of the opening; normal points to the arch centre
    for (size_t i = 0; i + 1 < in.size(); i++) {
        unsigned b = (unsigned)v.size();
        float s0 = R * (ang[i] - aStart), s1 = R * (ang[i + 1] - aStart);
        glm::vec3 n0(-std::cos(ang[i]), -std::sin(ang[i]), 0), n1(-std::cos(ang[i + 1]), -std::sin(ang[i + 1]), 0);
        v.push_back({{in[i].x, in[i].y, T / 2}, n0, {s0, 0}, {0, 0, 1}});
        v.push_back({{in[i].x, in[i].y, -T / 2}, n0, {s0, T}, {0, 0, 1}});
        v.push_back({{in[i + 1].x, in[i + 1].y, -T / 2}, n1, {s1, T}, {0, 0, 1}});
        v.push_back({{in[i + 1].x, in[i + 1].y, T / 2}, n1, {s1, 0}, {0, 0, 1}});
        for (unsigned k : {0u, 1u, 2u, 0u, 2u, 3u}) idx.push_back(b + k);
    }
    // top and the two sides of the panel
    addQuad(v, idx, {0, H, 0}, {W / 2, 0, 0}, {0, 0, -T / 2}, {W, T});
    addQuad(v, idx, {W / 2, H / 2, 0}, {0, 0, -T / 2}, {0, H / 2, 0}, {T, H});
    addQuad(v, idx, {-W / 2, H / 2, 0}, {0, 0, T / 2}, {0, H / 2, 0}, {T, H});
    return Mesh(v, idx);
}

Mesh makePortalSurface(const DoorShape& s, float depth) {
    std::vector<Vertex> v; std::vector<unsigned> idx;
    float d = std::sqrt(s.R * s.R - s.a * s.a);    // height of the arch centre above the jambs
    glm::vec2 c(0, s.J + d);
    // outline, counter-clockwise: right foot, up the right jamb, over the arch, down the left jamb
    std::vector<glm::vec2> out = {{s.a, 0}};
    float a0 = std::atan2(-d, s.a), a1 = 3.14159265f - a0;
    for (int i = 0; i <= 48; i++) {
        float t = a0 + (a1 - a0) * i / 48.0f;
        out.push_back(c + s.R * glm::vec2(std::cos(t), std::sin(t)));
    }
    out.push_back({-s.a, 0});
    // front and back: triangle fans around the arch centre (every outline point can "see" it)
    for (float z : {0.0f, -depth}) {
        unsigned centre = (unsigned)v.size();
        glm::vec3 n(0, 0, z == 0 ? 1 : -1);
        v.push_back({{c, z}, n, c, {1, 0, 0}});
        for (glm::vec2 q : out) v.push_back({{q, z}, n, q, {1, 0, 0}});
        for (unsigned i = 0; i < out.size(); i++) // closed loop: the last point connects back to the first
            for (unsigned k : {centre, centre + 1 + i, centre + 1 + (i + 1) % (unsigned)out.size()}) idx.push_back(k);
    }
    // sides: a strip along the outline between z = 0 and z = -depth
    for (unsigned i = 0; i < out.size(); i++) {
        glm::vec2 p = out[i], q = out[(i + 1) % out.size()];
        unsigned b = (unsigned)v.size();
        for (glm::vec3 r : {glm::vec3(p, 0), glm::vec3(q, 0), glm::vec3(q, -depth), glm::vec3(p, -depth)})
            v.push_back({r, {0, 0, 1}, {r.x, r.y}, {1, 0, 0}});
        for (unsigned k : {0u, 1u, 2u, 0u, 2u, 3u}) idx.push_back(b + k);
    }
    return Mesh(v, idx);
}
