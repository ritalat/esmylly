#pragma once

#include "api_decl.hh"

#include "box3d/id.h"
#include "glm/glm.hpp"
#include "glm/gtc/quaternion.hpp"

#include <functional>
#include <vector>

namespace mly {

class Node;

// The rigid body moving a node. It's made by PhysicsWorld::addBody() and owned by the node, so deleting the node takes
// the body out of the world. The world may be deleted first; the node then just stays where it was.
class MYLLY_API Body
{
public:
    enum class Type
    {
        Static,    // Never moves on its own
        Kinematic, // Moves at the velocity it's given, pushing dynamic bodies but not pushed by anything
        Dynamic    // Moved by gravity, collisions and forces
    };

    ~Body();
    Body(const Body &) = delete;
    Body &operator=(const Body &) = delete;

    // For calling Box3D's own functions (box3d/box3d.h), e.g. b3Body_ApplyLinearImpulseToCenter(). Don't use its
    // b3Body_SetTransform(), which leaves the node behind, or change the user data, which is the Node
    b3BodyId id() const;
    // Moves the body and its node to a position and rotation in the world, keeping its velocity. 
    // Whatever was resting on the body wakes up
    void teleport(const glm::vec3 &position, const glm::quat &rotation);

private:
    friend class PhysicsWorld;

    struct Pose
    {
        glm::vec3 position;
        glm::quat rotation;
    };

    Body(Node &node, b3WorldId world, b3BodyId id, const Pose &pose);
    bool exists() const;
    void moveNode(const Pose &pose);

    Node &m_node;
    b3WorldId m_world;
    b3BodyId m_id;
    Pose m_previous;
    Pose m_current;
};

// A Box3D world, simulated in fixed 60 Hz timesteps
class MYLLY_API PhysicsWorld
{
public:
    static constexpr float timeStep = 1.0f / 60.0f;

    explicit PhysicsWorld(const glm::vec3 &gravity = glm::vec3(0.0f, -10.0f, 0.0f));
    ~PhysicsWorld();
    PhysicsWorld(const PhysicsWorld &) = delete;
    PhysicsWorld &operator=(const PhysicsWorld &) = delete;

    // Gives the node a body where it currently is in the world, which moves the node from then on. Its collision shape
    // is the node's own if it's a Shape, otherwise the box of its bounds().
    Body &addBody(Node &node, Body::Type type);

    // Advances the simulation in as many timesteps as fit, the rest is left for the next call. After a long pause
    // the simulation falls behind rather than catching up all at once. The nodes that move are updated to between
    // where the last two timesteps left their bodies
    void simulate(float seconds);
    // Advances it by exactly one timestep, updating the nodes where it leaves their bodies
    void step();

    // For calling Box3D's own functions. Bodies created with them must leave their user data null
    b3WorldId id() const;

    // Called before every timestep, to steer bodies by input
    std::function<void()> beforeStep;

private:
    void advance();
    void lerpMoved(float fraction);

    b3WorldId m_id;
    float m_pendingTime;
    std::vector<b3BodyId> m_moved;
};

} // namespace mly
