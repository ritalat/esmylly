#include "physics.hh"

#include "node.hh"
#include "shape.hh"

#include "box3d/box3d.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace mly {

namespace {

// Box3D's recommended number of solver iterations per timestep
constexpr int subSteps = 4;
// The most time update() catches up on at once, in seconds
constexpr float maxPendingTime = 0.25f;

// Box3D has no planes, so they're boxes this thick, with their top at the plane
constexpr float planeThickness = 1.0f;

// How far off a scale or an angle's cosine may be, from the rounding in composing matrices
constexpr float tolerance = 1e-3f;

b3Vec3 toBox3d(const glm::vec3 &v)
{
    return {v.x, v.y, v.z};
}

b3Quat toBox3d(const glm::quat &q)
{
    return {{q.x, q.y, q.z}, q.w};
}

glm::vec3 toGlm(const b3Vec3 &v)
{
    return glm::vec3(v.x, v.y, v.z);
}

glm::quat toGlm(const b3Quat &q)
{
    return glm::quat(q.s, q.v.x, q.v.y, q.v.z);
}

struct MatrixParts
{
    glm::vec3 position;
    glm::quat rotation;
    glm::vec3 scale;
};

bool isFinite(const glm::vec3 &v)
{
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// Splits a matrix into scaling, then rotating, then translating. False if it does anything else, i.e. mirrors or skews
bool splitMatrix(const glm::mat4 &m, MatrixParts &pose)
{
    glm::vec3 x(m[0]), y(m[1]), z(m[2]);
    pose.position = glm::vec3(m[3]);
    pose.scale = glm::vec3(glm::length(x), glm::length(y), glm::length(z));
    if (!isFinite(pose.position) || !isFinite(pose.scale) ||
        !(pose.scale.x > 0.0f) || !(pose.scale.y > 0.0f) || !(pose.scale.z > 0.0f))
        return false;

    glm::mat3 rotation(x / pose.scale.x, y / pose.scale.y, z / pose.scale.z);
    if (std::abs(glm::dot(rotation[0], rotation[1])) > tolerance ||
        std::abs(glm::dot(rotation[1], rotation[2])) > tolerance ||
        std::abs(glm::dot(rotation[2], rotation[0])) > tolerance ||
        glm::determinant(rotation) < 0.0f)
        return false;

    pose.rotation = glm::normalize(glm::quat_cast(rotation));
    return true;
}

bool isUniform(const glm::vec3 &scale)
{
    return std::abs(scale.y - scale.x) <= tolerance * scale.x && std::abs(scale.z - scale.x) <= tolerance * scale.x;
}

b3BodyType toBox3d(Body::Type type)
{
    switch (type) {
        case Body::Type::Static:
            return b3_staticBody;
        case Body::Type::Kinematic:
            return b3_kinematicBody;
        case Body::Type::Dynamic:
            return b3_dynamicBody;
    }
    throw std::invalid_argument("Unknown Body::Type");
}

void addBox(b3BodyId body, const b3ShapeDef &def, const glm::vec3 &halfExtents, const glm::vec3 &center)
{
    b3BoxHull hull = b3MakeOffsetBoxHull(halfExtents.x, halfExtents.y, halfExtents.z, toBox3d(center));
    b3CreateHullShape(body, &def, &hull.base);
}

void addShape(b3BodyId body, const b3ShapeDef &def, const Shape &shape)
{
    glm::vec3 halfExtents = shape.halfExtents();

    switch (shape.kind()) {
        case Shape::Kind::Box:
            addBox(body, def, halfExtents, glm::vec3(0.0f));
            break;
        case Shape::Kind::Sphere: {
            b3Sphere sphere = {toBox3d(glm::vec3(0.0f)), shape.radius()};
            b3CreateSphereShape(body, &def, &sphere);
            break;
        }
        case Shape::Kind::Capsule: {
            // One with no height between its hemispheres is turned into a sphere by box3d
            glm::vec3 center(0.0f, shape.halfHeight(), 0.0f);
            b3Capsule capsule = {toBox3d(-center), toBox3d(center), shape.radius()};
            b3CreateCapsuleShape(body, &def, &capsule);
            break;
        }
        case Shape::Kind::Plane:
            addBox(body, def, glm::vec3(halfExtents.x, 0.5f * planeThickness, halfExtents.z),
                   glm::vec3(0.0f, -0.5f * planeThickness, 0.0f));
            break;
    }
}

// The body of one of the world's body ids, unless it's been deleted or was created with Box3D's own functions
Body *bodyOf(b3BodyId id)
{
    if (!b3Body_IsValid(id))
        return nullptr;
    Node *node = static_cast<Node *>(b3Body_GetUserData(id));
    return node ? node->body() : nullptr;
}

} // namespace

Body::Body(Node &node, b3WorldId world, b3BodyId id, const Pose &pose):
    m_node(node),
    m_world(world),
    m_id(id),
    m_previous(pose),
    m_current(pose)
{
}

Body::~Body()
{
    if (exists())
        b3DestroyBody(m_id);
}

bool Body::exists() const
{
    // The world has to be checked too: a body id only holds the world's slot, so it could match an unrelated body of a
    // newer world that got the same slot
    return b3World_IsValid(m_world) && b3Body_IsValid(m_id);
}

b3BodyId Body::id() const
{
    return m_id;
}

void Body::teleport(const glm::vec3 &position, const glm::quat &rotation)
{
    if (!exists())
        return;

    // Sleeping bodies stay put even with nothing under them. Waking this one also wakes what it touches, but only if
    // it's a dynamic one, as the others don't sleep
    std::vector<b3ContactData> contacts(static_cast<size_t>(b3Body_GetContactCapacity(m_id)));
    int contactCount = b3Body_GetContactData(m_id, contacts.data(), static_cast<int>(contacts.size()));
    for (int i = 0; i < contactCount; ++i) {
        b3Body_SetAwake(b3Shape_GetBody(contacts[static_cast<size_t>(i)].shapeIdA), true);
        b3Body_SetAwake(b3Shape_GetBody(contacts[static_cast<size_t>(i)].shapeIdB), true);
    }
    b3Body_SetAwake(m_id, true);

    Pose pose = {position, glm::normalize(rotation)};
    b3Body_SetTransform(m_id, toBox3d(pose.position), toBox3d(pose.rotation));
    m_previous = m_current = pose;
    moveNode(pose);
}

void Body::moveNode(const Pose &pose)
{
    glm::vec3 position = pose.position;
    glm::quat rotation = pose.rotation;

    if (const Node *parent = m_node.parent()) {
        // From world space to the parent's, whose scale is uniform
        glm::mat4 parentWorld = parent->worldMatrix();
        glm::mat3 parentRotation = glm::mat3(parentWorld) / glm::length(glm::vec3(parentWorld[0]));
        position = glm::vec3(glm::inverse(parentWorld) * glm::vec4(position, 1.0f));
        rotation = glm::inverse(glm::normalize(glm::quat_cast(parentRotation))) * rotation;
    }

    m_node.translate(glm::mat4(1.0f), position);
    m_node.rotate(glm::mat4(1.0f), rotation);
}

PhysicsWorld::PhysicsWorld(const glm::vec3 &gravity):
    m_pendingTime(0.0f)
{
    b3WorldDef def = b3DefaultWorldDef();
    def.gravity = toBox3d(gravity);
    m_id = b3CreateWorld(&def);
    if (B3_IS_NULL(m_id))
        throw std::runtime_error("Can't create a Box3D world, there are too many already");
}

PhysicsWorld::~PhysicsWorld()
{
    b3DestroyWorld(m_id);
}

Body &PhysicsWorld::addBody(Node &node, Body::Type type)
{
    const std::string error = "Can't add a body to node '" + std::string(node.name()) + "': ";

    // A body under another would be carried along by it when drawn, but not in the simulation
    if (node.containsBody())
        throw std::invalid_argument(error + "it or a descendant already has one");
    for (const Node *ancestor = node.parent(); ancestor; ancestor = ancestor->parent()) {
        if (ancestor->body())
            throw std::invalid_argument(error + "an ancestor already has one");
    }

    MatrixParts pose;
    if (!splitMatrix(node.worldMatrix(), pose))
        throw std::invalid_argument(error + "it's mirrored, skewed or not finite");
    // Rotating the node under a non-uniform scale would skew it, even if it isn't skewed yet
    MatrixParts parentPose;
    if (node.parent() && (!splitMatrix(node.parent()->worldMatrix(), parentPose) || !isUniform(parentPose.scale)))
        throw std::invalid_argument(error + "its ancestors aren't scaled uniformly");

    const Shape *shape = dynamic_cast<const Shape *>(&node);
    Bounds bounds;
    if (shape) {
        if (glm::any(glm::greaterThan(glm::abs(pose.scale - 1.0f), glm::vec3(tolerance))))
            throw std::invalid_argument(error + "it's a scaled Shape");
        if (shape->kind() == Shape::Kind::Plane && type != Body::Type::Static)
            throw std::invalid_argument(error + "planes can only be static");
    } else {
        bounds = node.bounds();
        if (!bounds.valid || !isFinite(bounds.min) || !isFinite(bounds.max))
            throw std::invalid_argument(error + "it has no bounds");
    }

    b3BodyDef bodyDef = b3DefaultBodyDef();
    bodyDef.type = toBox3d(type);
    bodyDef.position = toBox3d(pose.position);
    bodyDef.rotation = toBox3d(pose.rotation);
    // Nodes can't be copied or moved, so the pointer is good for as long as the node, which owns the body
    bodyDef.userData = &node;
    b3BodyId id = b3CreateBody(m_id, &bodyDef);
    node.m_body.reset(new Body(node, m_id, id, {pose.position, pose.rotation}));

    b3ShapeDef shapeDef = b3DefaultShapeDef();
    if (shape)
        addShape(id, shapeDef, *shape);
    else
        addBox(id, shapeDef, 0.5f * (bounds.max - bounds.min) * pose.scale,
               0.5f * (bounds.max + bounds.min) * pose.scale);

    return *node.m_body;
}

void PhysicsWorld::simulate(float seconds)
{
    m_pendingTime = std::min(m_pendingTime + std::max(seconds, 0.0f), maxPendingTime);
    while (m_pendingTime >= timeStep) {
        advance();
        m_pendingTime -= timeStep;
    }
    lerpMoved(m_pendingTime / timeStep);
}

void PhysicsWorld::step()
{
    advance();
    lerpMoved(1.0f);
}

void PhysicsWorld::advance()
{
    if (beforeStep)
        beforeStep();

    // What moved in the last step starts this one from where that left it
    std::vector<b3BodyId> movedBefore;
    movedBefore.swap(m_moved);
    for (b3BodyId id : movedBefore) {
        if (Body *body = bodyOf(id))
            body->m_previous = body->m_current;
    }

    b3World_Step(m_id, timeStep, subSteps);

    // Only the bodies that moved have an event. The events are gone after the next step, so they can't be left for the
    // last step of an update: a body falling asleep before that would miss its final move
    b3BodyEvents events = b3World_GetBodyEvents(m_id);
    for (int i = 0; i < events.moveCount; ++i) {
        const b3BodyMoveEvent &event = events.moveEvents[i];
        if (!event.userData)
            continue;

        b3WorldTransform transform = b3Body_GetTransform(event.bodyId);
        Body *body = static_cast<Node *>(event.userData)->body();
        body->m_current = {toGlm(transform.p), toGlm(transform.q)};
        m_moved.push_back(event.bodyId);
    }

    // Update stopped nodes
    for (b3BodyId id : movedBefore) {
        Body *body = bodyOf(id);
        if (body && body->m_current.position == body->m_previous.position &&
            body->m_current.rotation == body->m_previous.rotation)
            body->moveNode(body->m_current);
    }
}

void PhysicsWorld::lerpMoved(float fraction)
{
    for (b3BodyId id : m_moved) {
        if (Body *body = bodyOf(id)) {
            body->moveNode({glm::mix(body->m_previous.position, body->m_current.position, fraction),
                            glm::slerp(body->m_previous.rotation, body->m_current.rotation, fraction)});
        }
    }
}

b3WorldId PhysicsWorld::id() const
{
    return m_id;
}

} // namespace mly
