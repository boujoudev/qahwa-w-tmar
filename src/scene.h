#pragma once
#include <glm/glm.hpp>
#include <vector>
#include "mesh.h"

struct Object {
    Mesh mesh;          // GL handles: copying an Object shares the same GPU buffers
    glm::mat4 model;
    bool dynamic = false; // moves at run time -> keep it separate (not merged by batching)
};

struct PointLight {
    glm::vec3 pos, color;
};

// Something the player cannot walk into, seen from above (xz plane): a circle (r > 0) or a box [lo, hi].
struct Collider {
    glm::vec2 lo{0.0f}, hi{0.0f}; // box
    glm::vec2 c{0.0f};            // circle centre
    float r = 0.0f;
};

struct Scene {
    std::vector<Object> objects;
    std::vector<PointLight> lights;
    glm::mat4 portal{1.0f}; // this world's portal: portal space (doorway in z = 0, front = +Z) -> world
    std::vector<Collider> colliders;
    // oasis: the basket of dates (kept out of `objects`: it travels between the worlds)
    std::vector<Object> basket;  // its parts, in the basket's own space
    glm::mat4 basketAt{1.0f};    // basket space -> world, where it starts
    float basketBottom = 0.0f;   // lowest y of the basket in its own space (to stand it on a surface)
    // courtyard: where the dates go, and where the steam comes from
    glm::vec3 basketSpot{0.0f}, steamFrom{0.0f};
};

const DoorShape DOOR;      // the doorway shape of both portals

// West ed-dar: the courtyard of a Casbah house. Centre at the origin, patio 8 x 8 m,
// galleries on two levels, back walls at +/-6 m.
Scene buildCourtyard();

// The oasis near Biskra: same world coordinates, but 3 km away (never visible from the courtyard).
const glm::vec3 OASIS{0.0f, 0.0f, -3000.0f};
float duneHeight(float x, float z);   // ground height at (x, z), relative to OASIS
Scene buildOasis();
