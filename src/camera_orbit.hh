#pragma once

#include "api_decl.hh"
#include "esmylly.hh"

#include "glm/glm.hpp"
#include "SDL3/SDL.h"

#include <cstdint>

namespace mly {

class MYLLY_API CameraOrbit
{
public:
    CameraOrbit(EsMylly *parent);
    void event(SDL_Event *event);
    void iterate();
    const glm::mat4 &view() const;
    const glm::mat4 &projection() const;

    bool isMoving() const;
    // Looks at a sphere from the default direction and scales distance limits, zoom range and clip planes to
    // its size
    void frame(const glm::vec3 &center, float radius);

    struct CameraData
    {
        glm::vec3 position = glm::vec3(0.0f, 0.0f, 3.0f);
        glm::vec3 target = glm::vec3(0.0f, 0.0f, 0.0f);
        glm::vec3 worldUp = glm::vec3(0.0f, 1.0f, 0.0f);
        float fov = 45.0f;
        float sensitivity = 0.2f;
        // Fraction of the distance each mouse wheel notch zooms by
        float zoomStep = 0.1f;
        float yaw = 90.0f;
        float pitch = 0.0f;
        float radius = 5.0f;
        float minRadius = 0.5f;
        float maxRadius = 50.0f;
        float nearPlane = 0.1f;
        float farPlane = 100.0f;
        uint64_t idleTimeoutMs = 1000;
    };
    CameraData data;

private:
    EsMylly *m_parent;
    glm::mat4 m_view;
    glm::mat4 m_projection;
    uint64_t m_lastInputTicks;
};

} // namespace mly
