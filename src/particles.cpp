#include "particles.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

using namespace glm;

static float rnd() { return float(rand()) / RAND_MAX; } // 0..1

void Billboards::init() {
    shader = Shader("steam.vert", "steam.frag");
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    // per-INSTANCE attributes (divisor 1): one (position, size) + one opacity per particle;
    // the 4 corners of each quad are made in the vertex shader from gl_VertexID
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
    glVertexAttribDivisor(0, 1);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(4 * sizeof(float)));
    glVertexAttribDivisor(1, 1);
}

void Steam::update(float dt, vec3 from, bool emitting) {
    if (emitting) toSpawn += dt * 25.0f;                       // 25 puffs per second
    for (; toSpawn >= 1.0f; toSpawn -= 1.0f)
        ps.push_back({from + vec3(rnd() - 0.5f, 0, rnd() - 0.5f) * 0.03f,
                      vec3((rnd() - 0.5f) * 0.03f, 0.12f + 0.05f * rnd(), (rnd() - 0.5f) * 0.03f), 0, 2.5f + rnd(), rnd() * 100});
    for (Particle& p : ps) {
        p.age += dt;
        // hot air rises (buoyancy) and slows down as it cools; a swirling breeze bends the column
        p.vel.y += (0.05f - 0.35f * p.vel.y) * dt;
        p.vel.x += 0.08f * std::sin(p.age * 2.3f + p.seed) * dt;
        p.vel.z += 0.08f * std::cos(p.age * 1.7f + p.seed * 1.3f) * dt;
        p.pos += p.vel * dt;
    }
    ps.erase(std::remove_if(ps.begin(), ps.end(), [](const Particle& p) { return p.age > p.life; }), ps.end());
}

void Steam::draw(const mat4& view, const mat4& proj, vec3 eye, vec3 light) {
    if (ps.empty()) return;
    // transparent things must be drawn back to front (far ones first), or the blending order is wrong
    std::sort(ps.begin(), ps.end(), [&](const Particle& a, const Particle& b) {
        return length(a.pos - eye) > length(b.pos - eye);
    });
    std::vector<float> data;
    for (const Particle& p : ps) {
        float t = p.age / p.life;
        float size = 0.02f + 0.12f * t;                         // the puff spreads as it rises
        float alpha = 0.35f * std::sin(3.14159f * std::sqrt(t)); // fades in quickly, then thins out
        data.insert(data.end(), {p.pos.x, p.pos.y, p.pos.z, size, alpha});
    }
    bb.draw(data, view, proj, light);
}

void Billboards::draw(const std::vector<float>& data, const mat4& view, const mat4& proj, vec3 light, vec2 stretch) {
    if (data.empty()) return;
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, data.size() * sizeof(float), data.data(), GL_STREAM_DRAW);

    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);                // premultiplied alpha: "over" compositing
    glDepthMask(GL_FALSE);                                      // test against walls, but don't hide each other
    shader.use();
    shader.set("View", view);
    shader.set("Proj", proj);
    shader.set("light", light);
    shader.set("stretch", stretch);
    glBindVertexArray(vao);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(data.size() / 5));
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void Sand::update(float dt, vec3 eye, vec2 wind, const std::function<float(float, float)>& ground) {
    const int N = 500;
    while (ps.size() < N) {   // keep N puffs in a 60 m square around the viewer
        Particle p;
        p.pos = eye + vec3(rnd() - 0.5f, 0, rnd() - 0.5f) * 60.0f;
        p.h = 0.3f + 1.2f * rnd() * rnd();                      // mostly close to the ground
        p.vel = wind * (0.6f + 0.8f * rnd());
        p.age = 0; p.life = 3.0f + 3.0f * rnd(); p.seed = rnd() * 100;
        ps.push_back(p);
    }
    for (Particle& p : ps) {
        p.age += dt;
        float gust = 1.0f + 0.5f * std::sin(p.age * 1.3f + p.seed);   // the wind comes in gusts
        p.pos.x += p.vel.x * gust * dt;
        p.pos.z += p.vel.y * gust * dt;
        p.pos.y = ground(p.pos.x, p.pos.z) + p.h;                 // skims the dunes, up and down with them
    }
    ps.erase(std::remove_if(ps.begin(), ps.end(), [&](const Particle& p) {
        return p.age > p.life || std::abs(p.pos.x - eye.x) > 30.0f || std::abs(p.pos.z - eye.z) > 30.0f;
    }), ps.end());
}

void Sand::draw(const mat4& view, const mat4& proj, vec3 eye, vec3 light) {
    std::sort(ps.begin(), ps.end(), [&](const Particle& a, const Particle& b) {
        return length(a.pos - eye) > length(b.pos - eye);
    });
    std::vector<float> data;
    for (const Particle& p : ps) {
        float t = p.age / p.life;
        float size = 0.3f + 0.4f * p.h * (0.7f + 0.6f * t);   // flattened below: its half-height stays under h, no cut
        float alpha = 0.1f * std::sin(3.14159f * t);       // fades in and out: no popping
        data.insert(data.end(), {p.pos.x, p.pos.y, p.pos.z, size, alpha});
    }
    bb.draw(data, view, proj, light, vec2(3.0f, 0.6f));   // long, low streaks of dust
}
