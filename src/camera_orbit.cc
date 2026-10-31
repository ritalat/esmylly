#include "camera_orbit.hh"

#include "glm/glm.hpp"
#include "glm/gtc/matrix_transform.hpp"
#include "SDL3/SDL.h"

#include <cmath>

CameraOrbit::CameraOrbit(GLlelu *parent):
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
            data.radius -= float(event->wheel.y) * data.zoomSpeed;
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
                                    0.1f, 100.0f);
}

const glm::mat4 &CameraOrbit::view() const
{
    return m_view;
}

const glm::mat4 &CameraOrbit::projection() const
{
    return m_projection;
}
