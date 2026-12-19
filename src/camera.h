#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>

// First-person camera = TP 7 "FreeFly camera" + mouse look.
// The look direction comes from two angles: yaw (left/right) and pitch (up/down).
struct Camera {
    glm::vec3 pos{1.0f, 1.7f, 6.0f};    // south gallery, between two columns; 1.7 m = eye height
    float yaw = -90.0f, pitch = 0.0f;   // degrees; yaw -90 looks down -Z
    float fov = 60.0f;

    glm::vec3 front() const {
        float y = glm::radians(yaw), p = glm::radians(pitch);
        return glm::normalize(glm::vec3(cos(y) * cos(p), sin(p), sin(y) * cos(p)));
    }
    glm::vec3 right() const { return glm::normalize(glm::cross(front(), glm::vec3(0, 1, 0))); }
    glm::mat4 view() const { return glm::lookAt(pos, pos + front(), glm::vec3(0, 1, 0)); }
    glm::mat4 proj(float aspect) const { return glm::perspective(glm::radians(fov), aspect, 0.05f, 500.0f); }

    void look(float dx, float dy, float sensitivity = 0.1f) {
        yaw += dx * sensitivity;
        pitch = glm::clamp(pitch - dy * sensitivity, -89.0f, 89.0f); // avoid flipping over the top
    }
};
