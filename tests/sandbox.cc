#include "camera.hh"
#include "camera_orbit.hh"
#include "esmylly.hh"
#include "esmylly_main.hh"
#include "gui.hh"
#include "physics.hh"
#include "shader_set.hh"
#include "shape.hh"

#include "box3d/box3d.h"
#include "glad/gles2.h"
#include "glm/glm.hpp"
#include "glm/gtc/constants.hpp"
#include "glm/gtc/quaternion.hpp"
#include "SDL3/SDL.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>

using namespace mly;

const glm::vec2 floorHalfExtents(6.0f);
const int initialShapes = 24;
// Shapes that fell off the floor are deleted below this height
const float lowestHeight = -20.0f;
const glm::vec3 lightPosition(4.0f, 10.0f, 6.0f);
// How fast shapes are shot from the camera, in meters per second, and how far in front of it they start
const float shotSpeed = 30.0f;
const float shotDistance = 0.5f;
// Shots from the player go towards what the cursor points at, if it's at most this far away
const float aimDistance = 100.0f;

// The player is a capsule kept upright. It walks at playerSpeed in meters per second (sprinting at sprintFactor times
// that), changing its speed by at most groundAcceleration per second on the ground, or airAcceleration in the air
const float playerRadius = 0.3f;
const float playerHalfHeight = 0.5f;
const Checkerboard playerColors = { glm::vec3(1.0f, 0.0f, 1.0f), glm::vec3(0.0f, 0.0f, 0.0f) };
// Near the front edge of the floor, clear of where shapes are dropped
const glm::vec3 playerSpawn(0.0f, 1.5f, 4.5f);
const float playerSpeed = 4.0f;
const float sprintFactor = 1.5f;
const float groundAcceleration = 40.0f;
const float airAcceleration = 10.0f;
const float jumpSpeed = 5.0f;
// How the orbit camera starts following the player, and the point above its center it looks at
const float followDistance = 6.0f;
const float followPitch = 20.0f;
const glm::vec3 followOffset(0.0f, 0.5f, 0.0f);
// The player's collision category of its own, for aiming to look past it
const uint64_t playerCategory = 1;

// How much of the simulation runs before the only frame of a headless run, in seconds
const float headlessTime = 3.0f;

const Checkerboard shapeColors[] = {
    { glm::vec3(0.90f, 0.32f, 0.25f), glm::vec3(0.52f, 0.16f, 0.12f) },
    { glm::vec3(0.30f, 0.55f, 0.92f), glm::vec3(0.13f, 0.27f, 0.52f) },
    { glm::vec3(0.35f, 0.78f, 0.42f), glm::vec3(0.14f, 0.42f, 0.20f) },
    { glm::vec3(0.95f, 0.75f, 0.28f), glm::vec3(0.58f, 0.42f, 0.10f) },
};

struct CameraUBO
{
    glm::mat4 view;
    glm::mat4 projection;
};

struct SceneUBO
{
    glm::vec4 lightPos;
    glm::vec4 viewPos;
};

class SandboxES3: public EsMylly
{
public:
    SandboxES3(int argc, char *argv[]);
    virtual SDL_AppResult event(SDL_Event *event);
    virtual SDL_AppResult iterate();

private:
    float random(float min, float max);
    std::unique_ptr<Shape> nextShape();
    Body &addShape(std::unique_ptr<Shape> shape, const glm::vec3 &position);
    void dropShape(float minHeight, float maxHeight);
    // Mouse position in window coordinates, as in SDL's events
    void shootShape(float mouseX, float mouseY);
    void reset();

    void togglePlayer();
    void respawnPlayer();
    // Before each time step: steers the player towards the velocity its keys ask for, or brakes it
    void movePlayer();
    bool playerOnGround() const;
    // The player exists and the orbit camera follows it
    bool controllingPlayer() const;

    // Points the orbit camera at the floor
    void frameScene();
    void setFreeCamera(bool free);
    void updateCameraLabel();
    // Of whichever camera is in use
    const glm::mat4 &view() const;
    const glm::mat4 &projection() const;
    const glm::vec3 &viewPosition() const;

    CameraOrbit m_orbit;
    Camera m_freeCam;
    bool m_freeMode;
    ShaderSet m_shaders;
    unsigned int m_cameraUBO;
    unsigned int m_sceneUBO;
    PhysicsWorld m_world;
    std::unique_ptr<Shape> m_floor;
    std::vector<std::unique_ptr<Shape>> m_shapes;
    std::unique_ptr<Shape> m_player;
    // Always seeded the same, so every run starts out the same
    std::mt19937 m_random;
    uint64_t m_lastFrameTicks;
    Gui m_gui;
    Label *m_countLabel;
    Label *m_cameraLabel;
};

SandboxES3::SandboxES3(int argc, char *argv[]):
    EsMylly(argc, argv),
    m_orbit(this),
    m_freeCam(this),
    m_freeMode(false),
    m_cameraUBO(0),
    m_sceneUBO(0),
    m_floor(Shape::plane(floorHalfExtents)),
    m_lastFrameTicks(0),
    m_gui(this),
    m_countLabel(nullptr),
    m_cameraLabel(nullptr)
{
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);

    m_shaders.add("lighting.vert", "lighting.frag");

    glGenBuffers(1, &m_cameraUBO);
    glBindBuffer(GL_UNIFORM_BUFFER, m_cameraUBO);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(CameraUBO), NULL, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, m_cameraUBO);

    glGenBuffers(1, &m_sceneUBO);
    glBindBuffer(GL_UNIFORM_BUFFER, m_sceneUBO);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(SceneUBO), NULL, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, 1, m_sceneUBO);

    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    frameScene();
    // Shooting uses the matrices, and events can come before the first frame
    m_orbit.iterate();

    Panel *panel = m_gui.root().add<Panel>();
    panel->setPosition(10, 10);
    m_countLabel = panel->add<Label>();
    m_cameraLabel = panel->add<Label>();
    panel->add<Button>("Drop shape")->onClicked = [this]() { dropShape(5.0f, 7.0f); };
    panel->add<Button>("Reset")->onClicked = [this]() { reset(); };

    setFreeCamera(false);

    m_world.addBody(*m_floor, Body::Type::Static);
    m_world.beforeStep = [this]() { movePlayer(); };
    reset();

    if (headless()) {
        for (float time = 0.0f; time < headlessTime; time += PhysicsWorld::timeStep)
            m_world.step();
    }
}

float SandboxES3::random(float min, float max)
{
    return std::uniform_real_distribution<float>(min, max)(m_random);
}

std::unique_ptr<Shape> SandboxES3::nextShape()
{
    const Checkerboard &colors = shapeColors[m_random() % std::size(shapeColors)];

    switch (m_random() % 3) {
        case 0: {
            float x = random(0.2f, 0.6f), y = random(0.2f, 0.6f), z = random(0.2f, 0.6f);
            return Shape::box(glm::vec3(x, y, z), colors);
        }
        case 1:
            return Shape::sphere(random(0.25f, 0.5f), colors);
        default: {
            float radius = random(0.2f, 0.35f), halfHeight = random(0.2f, 0.5f);
            return Shape::capsule(radius, halfHeight, colors);
        }
    }
}

Body &SandboxES3::addShape(std::unique_ptr<Shape> shape, const glm::vec3 &position)
{
    shape->translate(position);
    float yaw = random(0.0f, glm::two_pi<float>()), tilt = random(0.0f, glm::pi<float>());
    shape->rotate(yaw, glm::vec3(0.0f, 1.0f, 0.0f));
    shape->rotate(tilt, glm::vec3(1.0f, 0.0f, 0.0f));

    Body &body = m_world.addBody(*shape, Body::Type::Dynamic);
    m_shapes.push_back(std::move(shape));
    return body;
}

void SandboxES3::dropShape(float minHeight, float maxHeight)
{
    std::unique_ptr<Shape> shape = nextShape();
    float x = random(-2.0f, 2.0f), y = random(minHeight, maxHeight), z = random(-2.0f, 2.0f);
    addShape(std::move(shape), glm::vec3(x, y, z));
}

void SandboxES3::shootShape(float mouseX, float mouseY)
{
    // Where to aim on the screen, from -1 to 1 with y up. A grabbed mouse has no cursor, so that's the middle then
    glm::vec2 aim(0.0f);
    if (!windowGrab()) {
        Size window = windowSize();
        aim.x = 2.0f * mouseX / static_cast<float>(window.width) - 1.0f;
        aim.y = 1.0f - 2.0f * mouseY / static_cast<float>(window.height);
    }

    // Undo the projection, then the view's rotation
    glm::vec3 viewDirection(aim.x / projection()[0][0], aim.y / projection()[1][1], -1.0f);
    glm::vec3 direction = glm::normalize(glm::transpose(glm::mat3(view())) * viewDirection);
    glm::vec3 from = viewPosition();
    float clearance = shotDistance;

    if (controllingPlayer()) {
        // From the player instead, towards what the cursor points at past it
        b3QueryFilter filter = b3DefaultQueryFilter();
        filter.maskBits = ~playerCategory;
        glm::vec3 ray = direction * aimDistance;
        b3RayResult hit = b3World_CastRayClosest(m_world.id(), { from.x, from.y, from.z }, { ray.x, ray.y, ray.z },
                                                 filter);
        glm::vec3 target = hit.hit ? glm::vec3(hit.point.x, hit.point.y, hit.point.z) : from + ray;

        from = glm::vec3(m_player->worldMatrix()[3]);
        // Unless the target touches the player, which leaves no direction to speak of
        if (glm::length(target - from) > playerRadius)
            direction = glm::normalize(target - from);
        clearance += m_player->halfExtents().y;
    }

    std::unique_ptr<Shape> shape = nextShape();
    float distance = clearance + glm::length(shape->halfExtents());
    Body &body = addShape(std::move(shape), from + direction * distance);

    glm::vec3 velocity = direction * shotSpeed;
    b3Body_SetLinearVelocity(body.id(), { velocity.x, velocity.y, velocity.z });
}

void SandboxES3::reset()
{
    // Their bodies go with them
    m_shapes.clear();
    m_random.seed(std::mt19937::default_seed);
    for (int i = 0; i < initialShapes; ++i)
        dropShape(1.0f, 12.0f);
    if (m_player)
        respawnPlayer();
}

void SandboxES3::togglePlayer()
{
    if (controllingPlayer()) {
        m_player.reset();
        frameScene();
        updateCameraLabel();
        return;
    }

    if (!m_player) {
        m_player = Shape::capsule(playerRadius, playerHalfHeight, playerColors);
        m_player->translate(playerSpawn);
        b3BodyId id = m_world.addBody(*m_player, Body::Type::Dynamic).id();

        // Upright, always awake to take input, and without friction, which would hold it against walls in midair.
        // movePlayer() does the braking instead
        b3MotionLocks locks = {};
        locks.angularX = locks.angularY = locks.angularZ = true;
        b3Body_SetMotionLocks(id, locks);
        b3Body_EnableSleep(id, false);
        b3ShapeId shape;
        b3Body_GetShapes(id, &shape, 1);
        b3Shape_SetFriction(shape, 0.0f);
        b3Filter filter = b3Shape_GetFilter(shape);
        filter.categoryBits = playerCategory;
        b3Shape_SetFilter(shape, filter, false);

        // Behind it, looking past it at the floor
        m_orbit.data.yaw = CameraOrbit::CameraData().yaw;
        m_orbit.data.pitch = followPitch;
        m_orbit.data.radius = followDistance;
    }
    setFreeCamera(false);
}

void SandboxES3::respawnPlayer()
{
    m_player->body()->teleport(playerSpawn, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
    b3Body_SetLinearVelocity(m_player->body()->id(), { 0.0f, 0.0f, 0.0f });
}

void SandboxES3::movePlayer()
{
    if (!m_player)
        return;

    b3BodyId id = m_player->body()->id();
    bool onGround = playerOnGround();

    // x to the camera's right, y away from it
    glm::vec2 input(0.0f);
    bool jump = false, sprint = false;
    if (controllingPlayer()) {
        const bool *keys = SDL_GetKeyboardState(nullptr);
        input.x = static_cast<float>(keys[SDL_SCANCODE_D]) - static_cast<float>(keys[SDL_SCANCODE_A]);
        input.y = static_cast<float>(keys[SDL_SCANCODE_W]) - static_cast<float>(keys[SDL_SCANCODE_S]);
        jump = keys[SDL_SCANCODE_SPACE];
        sprint = keys[SDL_SCANCODE_LSHIFT];
    }

    b3Vec3 velocity = b3Body_GetLinearVelocity(id);
    glm::vec2 horizontal(velocity.x, velocity.z);

    // Coasting through the air, but braking on the ground when there's no input, as friction would
    if (input != glm::vec2(0.0f) || onGround) {
        // The orbit camera is at its yaw angle around the player, in the XZ plane (as x, z here)
        float yaw = glm::radians(m_orbit.data.yaw);
        glm::vec2 forward(-std::cos(yaw), -std::sin(yaw));
        glm::vec2 right(-forward.y, forward.x);

        glm::vec2 target(0.0f);
        if (input != glm::vec2(0.0f))
            target = glm::normalize(forward * input.y + right * input.x) * playerSpeed * (sprint ? sprintFactor : 1.0f);

        glm::vec2 change = target - horizontal;
        float maxChange = (onGround ? groundAcceleration : airAcceleration) * PhysicsWorld::timeStep;
        if (glm::length(change) > maxChange)
            change *= maxChange / glm::length(change);
        horizontal += change;
    }

    if (jump && onGround)
        velocity.y = jumpSpeed;

    b3Body_SetLinearVelocity(id, { horizontal.x, velocity.y, horizontal.y });
}

bool SandboxES3::playerOnGround() const
{
    b3BodyId id = m_player->body()->id();
    std::vector<b3ContactData> contacts(static_cast<size_t>(b3Body_GetContactCapacity(id)));
    int count = b3Body_GetContactData(id, contacts.data(), static_cast<int>(contacts.size()));

    for (int i = 0; i < count; ++i) {
        const b3ContactData &contact = contacts[static_cast<size_t>(i)];
        // Normals point from shape A to shape B, so the ground's points up when the player is B
        b3BodyId bodyA = b3Shape_GetBody(contact.shapeIdA);
        float towardsPlayer = B3_ID_EQUALS(bodyA, id) ? -1.0f : 1.0f;
        for (int m = 0; m < contact.manifoldCount; ++m) {
            // Ground is anything less steep than about 45 degrees
            if (contact.manifolds[m].pointCount > 0 && towardsPlayer * contact.manifolds[m].normal.y > 0.7f)
                return true;
        }
    }
    return false;
}

bool SandboxES3::controllingPlayer() const
{
    return m_player && !m_freeMode;
}

void SandboxES3::frameScene()
{
    m_orbit.frame(glm::vec3(0.0f, 0.5f, 0.0f), floorHalfExtents.x);
    m_orbit.data.pitch = 25.0f;
}

void SandboxES3::setFreeCamera(bool free)
{
    if (free && !m_freeMode) {
        // Start where the orbit camera is, looking the same way
        m_freeCam.data.position = m_orbit.data.position;
        m_freeCam.data.yaw = m_orbit.data.yaw + 180.0f;
        m_freeCam.data.pitch = -m_orbit.data.pitch;
        m_freeCam.data.fov = m_orbit.data.fov;
        m_freeCam.data.nearPlane = m_orbit.data.nearPlane;
        m_freeCam.data.farPlane = m_orbit.data.farPlane;
        // Cross the floor in about 1.5 seconds (speed is in units per millisecond)
        m_freeCam.data.speed = 2.0f * floorHalfExtents.x / 1500.0f;
        // Without this, a movement key held down already would move it for all the time it wasn't in use
        m_freeCam.iterate(false);
    }
    m_freeMode = free;
    updateCameraLabel();
}

void SandboxES3::updateCameraLabel()
{
    m_cameraLabel->setText(m_freeMode ? "Camera: Free" : m_player ? "Camera: Player" : "Camera: Orbit");
}

const glm::mat4 &SandboxES3::view() const
{
    return m_freeMode ? m_freeCam.view() : m_orbit.view();
}

const glm::mat4 &SandboxES3::projection() const
{
    return m_freeMode ? m_freeCam.projection() : m_orbit.projection();
}

const glm::vec3 &SandboxES3::viewPosition() const
{
    return m_freeMode ? m_freeCam.data.position : m_orbit.data.position;
}

SDL_AppResult SandboxES3::event(SDL_Event *event)
{
    if (m_gui.event(event))
        return SDL_APP_CONTINUE;

    if (event->type == SDL_EVENT_KEY_UP && event->key.scancode == SDL_SCANCODE_C)
        setFreeCamera(!m_freeMode);
    if (event->type == SDL_EVENT_MOUSE_BUTTON_DOWN && event->button.button == SDL_BUTTON_RIGHT)
        shootShape(event->button.x, event->button.y);
    if (event->type == SDL_EVENT_KEY_UP && event->key.scancode == SDL_SCANCODE_B)
        togglePlayer();
    if (event->type == SDL_EVENT_KEY_DOWN && event->key.scancode == SDL_SCANCODE_E)
        dropShape(5.0f, 7.0f);
    if (event->type == SDL_EVENT_KEY_DOWN && event->key.scancode == SDL_SCANCODE_SPACE && !m_freeMode && !m_player)
        dropShape(5.0f, 7.0f);
    if (event->type == SDL_EVENT_KEY_DOWN && event->key.scancode == SDL_SCANCODE_R && !event->key.repeat)
        reset();

    if (m_freeMode)
        m_freeCam.event(event);
    else
        m_orbit.event(event);

    return EsMylly::event(event);
}

SDL_AppResult SandboxES3::iterate()
{
    uint64_t now = SDL_GetTicksNS();
    if (m_lastFrameTicks)
        m_world.simulate(static_cast<float>(now - m_lastFrameTicks) / static_cast<float>(SDL_NS_PER_SECOND));
    m_lastFrameTicks = now;

    m_shapes.erase(std::remove_if(m_shapes.begin(), m_shapes.end(), [](const std::unique_ptr<Shape> &shape) {
        return shape->worldMatrix()[3].y < lowestHeight;
    }), m_shapes.end());
    if (m_player && m_player->worldMatrix()[3].y < lowestHeight)
        respawnPlayer();

    m_countLabel->setText("Shapes: " + std::to_string(m_shapes.size()) +
                          " (" + std::to_string(b3World_GetAwakeBodyCount(m_world.id())) + " awake)");

    if (controllingPlayer())
        m_orbit.data.target = glm::vec3(m_player->worldMatrix()[3]) + followOffset;
    if (m_freeMode)
        m_freeCam.iterate();
    else
        m_orbit.iterate();

    glClearColor(0.0f, 0.0f, 0.5f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    CameraUBO cameraData {
        .view = view(),
        .projection = projection()
    };
    glBindBuffer(GL_UNIFORM_BUFFER, m_cameraUBO);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(cameraData), &cameraData);

    SceneUBO sceneData {
        .lightPos = glm::vec4(lightPosition, 0.0f),
        .viewPos = glm::vec4(viewPosition(), 0.0f)
    };
    glBindBuffer(GL_UNIFORM_BUFFER, m_sceneUBO);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(sceneData), &sceneData);

    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    m_floor->draw(m_shaders);
    for (const std::unique_ptr<Shape> &shape : m_shapes)
        shape->draw(m_shaders);
    if (m_player)
        m_player->draw(m_shaders);

    m_gui.draw();

    return EsMylly::iterate();
}

ESMYLLY_MAIN_IMPLEMENTATION(SandboxES3)
