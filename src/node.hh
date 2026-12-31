#pragma once

#include "api_decl.hh"
#include "model.hh"

#include "glm/glm.hpp"
#include "glm/gtc/quaternion.hpp"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace mly {

class Body;
class Shader;
class ShaderSet;

// Base scene graph node that does not own any meshes. The mesh data lives on a derived node type
// like (glTF) Himmeli or (procedural) Shape. Can be moved by physics, see PhysicsWorld::addBody()
class MYLLY_API Node
{
public:
    explicit Node(std::string name, const Mesh *mesh = nullptr);
    virtual ~Node();
    Node(const Node &) = delete;
    Node &operator=(const Node &) = delete;

    void scale(const glm::mat4 &m, const glm::vec3 &v);
    void scale(const glm::vec3 &v);
    void rotate(const glm::mat4 &m, const float angle, const glm::vec3 &v);
    void rotate(const float angle, const glm::vec3 &v);
    void rotate(const glm::mat4 &m, const glm::quat &q);
    void rotate(const glm::quat &q);
    void translate(const glm::mat4 &m, const glm::vec3 &v);
    void translate(const glm::vec3 &v);
    glm::mat4 localMatrix() const;
    // The local matrix composed with every ancestor's
    glm::mat4 worldMatrix() const;

    void addChild(std::unique_ptr<Node> child);
    const std::vector<std::unique_ptr<Node>> &children() const;
    Node *parent() const;
    const Mesh *mesh() const;
    std::string_view name() const;
    // The body moving this node, or nullptr if it has none. While it has one, the setters above are only for its
    // scale: move it with Body::teleport(), or Box3D's forces and velocities
    Body *body() const;
    // Whether this node or any descendant has a body
    bool containsBody() const;

    // Draws this node and its descendants where they are in the world (ancestors' transforms included), each
    // primitive with the shader that suits it best
    void draw(ShaderSet &shaders);
    // Bounds of this node's and its descendants' meshes in this node's own space: the descendants' transforms
    // are applied, this node's own isn't
    Bounds bounds() const;

protected:
    void setMesh(const Mesh *mesh);

    glm::mat4 m_scale;
    glm::mat4 m_rotate;
    glm::mat4 m_translate;

private:
    friend class PhysicsWorld;
    void drawSubtree(ShaderSet &shaders, const glm::mat4 &parentWorld, GLRenderState &state) const;
    void accumulateBounds(const glm::mat4 &toBoundsSpace, Bounds &bounds) const;

    unsigned int m_modelUBO;
    std::string m_name;
    const Mesh *m_mesh;
    Node *m_parent;
    std::vector<std::unique_ptr<Node>> m_children;
    std::unique_ptr<Body> m_body;
};

} // namespace mly
