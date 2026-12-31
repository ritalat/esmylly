#include "camera_orbit.hh"

#include "glm/glm.hpp"
#include "glm/gtc/matrix_transform.hpp"
#include "SDL3/SDL.h"

#include <cmath>

namespace mly {

CameraOrbit::CameraOrbit(EsMylly *parent):
    m_parent(parent),
    m_lastInputTicks(0)
{
}

void CameraOrbit::event(SDL_Event *event)
{
    switch (event->type) {
        case SDL_EVENT_MOUSE_MOTION:
            if (m_parent->windowGrab() || SDL_BUTTON_LMASK & event->motion.state) {
                data.yaw += static_cast<float>(event->motion.xrel) * data.sensitivity;
                data.pitch += static_cast<float>(event->motion.yrel) * data.sensitivity;
                if (data.pitch > 89.0f)
                    data.pitch = 89.0f;
                if (data.pitch < -89.0f)
                    data.pitch = -89.0f;
                m_lastInputTicks = SDL_GetTicks();
            }
            break;

        case SDL_EVENT_MOUSE_WHEEL:
            // Proportional, so zooming feels the same for tiny and huge models
            data.radius *= std::pow(1.0f - data.zoomStep, event->wheel.y);
            if (data.radius < data.minRadius)
                data.radius = data.minRadius;
            if (data.radius > data.maxRadius)
                data.radius = data.maxRadius;
            m_lastInputTicks = SDL_GetTicks();
            break;

        default:
            break;
    }
}

bool CameraOrbit::isMoving() const
{
    return m_lastInputTicks > 0 && (SDL_GetTicks() - m_lastInputTicks) < data.idleTimeoutMs;
}

void CameraOrbit::iterate()
{
    float yaw = glm::radians(data.yaw);
    float pitch = glm::radians(data.pitch);

    glm::vec3 offset(data.radius * cos(pitch) * cos(yaw),
                     data.radius * sin(pitch),
                     data.radius * cos(pitch) * sin(yaw));

    data.position = data.target + offset;

    m_view = glm::lookAt(data.position, data.target, data.worldUp);
    m_projection = glm::perspective(glm::radians(data.fov),
                                    static_cast<float>(m_parent->fbSize().width) / static_cast<float>(m_parent->fbSize().height),
                                    data.nearPlane, data.farPlane);
}

void CameraOrbit::frame(const glm::vec3 &center, float radius)
{
    if (!(radius > 0.0f) || !std::isfinite(radius))
        radius = 1.0f;

    const CameraData defaults;
    float distance = radius / std::sin(glm::radians(data.fov) * 0.5f) * 1.1f;

    data.target = center;
    data.yaw = defaults.yaw;
    data.pitch = defaults.pitch;
    data.radius = distance;
    data.minRadius = distance * 0.02f;
    data.maxRadius = distance * 20.0f;
    data.nearPlane = distance * 0.01f;
    data.farPlane = (data.maxRadius + radius) * 1.5f;
}

const glm::mat4 &CameraOrbit::view() const
{
    return m_view;
}

const glm::mat4 &CameraOrbit::projection() const
{
    return m_projection;
}

} // namespace mly
