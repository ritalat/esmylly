#include "node.hh"

#include "physics.hh"

#include "glm/gtc/matrix_transform.hpp"

#include <stdexcept>
#include <utility>

namespace mly {

Node::Node(std::string name, const Mesh *mesh):
    m_scale(1.0f),
    m_rotate(1.0f),
    m_translate(1.0f),
    m_modelUBO(0),
    m_name(std::move(name)),
    m_mesh(mesh),
    m_parent(nullptr)
{
}

Node::~Node()
{
    if (m_modelUBO)
        glDeleteBuffers(1, &m_modelUBO);
}

void Node::scale(const glm::mat4 &m, const glm::vec3 &v)
{
    m_scale = glm::scale(m, v);
}

void Node::scale(const glm::vec3 &v)
{
    m_scale = glm::scale(m_scale, v);
}

void Node::rotate(const glm::mat4 &m, const float angle, const glm::vec3 &v)
{
    m_rotate = glm::rotate(m, angle, v);
}

void Node::rotate(const float angle, const glm::vec3 &v)
{
    m_rotate = glm::rotate(m_rotate, angle, v);
}

void Node::rotate(const glm::mat4 &m, const glm::quat &q)
{
    m_rotate = m * glm::mat4_cast(q);
}

void Node::rotate(const glm::quat &q)
{
    m_rotate = m_rotate * glm::mat4_cast(q);
}

void Node::translate(const glm::mat4 &m, const glm::vec3 &v)
{
    m_translate = glm::translate(m, v);
}

void Node::translate(const glm::vec3 &v)
{
    m_translate = glm::translate(m_translate, v);
}

glm::mat4 Node::localMatrix() const
{
    return m_translate * m_rotate * m_scale;
}

glm::mat4 Node::worldMatrix() const
{
    glm::mat4 world = localMatrix();
    for (const Node *ancestor = m_parent; ancestor; ancestor = ancestor->m_parent)
        world = ancestor->localMatrix() * world;
    return world;
}

void Node::addChild(std::unique_ptr<Node> child)
{
    if (child->containsBody())
        throw std::logic_error("Node '" + child->m_name + "' can't become a child, it or a descendant has a body");

    child->m_parent = this;
    m_children.push_back(std::move(child));
}

const std::vector<std::unique_ptr<Node>> &Node::children() const
{
    return m_children;
}

Node *Node::parent() const
{
    return m_parent;
}

const Mesh *Node::mesh() const
{
    return m_mesh;
}

std::string_view Node::name() const
{
    return m_name;
}

Body *Node::body() const
{
    return m_body.get();
}

bool Node::containsBody() const
{
    if (m_body)
        return true;
    for (const auto &child : m_children) {
        if (child->containsBody())
            return true;
    }
    return false;
}

void Node::setMesh(const Mesh *mesh)
{
    m_mesh = mesh;
}

void Node::draw(ShaderSet &shaders)
{
    if (!m_modelUBO) {
        glGenBuffers(1, &m_modelUBO);
        glBindBuffer(GL_UNIFORM_BUFFER, m_modelUBO);
        glBufferData(GL_UNIFORM_BUFFER, sizeof(ModelUBO), NULL, GL_DYNAMIC_DRAW);
    }

    glBindBufferBase(GL_UNIFORM_BUFFER, 2, m_modelUBO);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    GLRenderState state {
        .boundVAO = 0,
        .modelUBO = m_modelUBO,
        .boundMaterialUBO = 0,
        .boundShader = nullptr
    };

    drawSubtree(shaders, m_parent ? m_parent->worldMatrix() : glm::mat4(1.0f), state);
}

void Node::drawSubtree(ShaderSet &shaders, const glm::mat4 &parentWorld, GLRenderState &state) const
{
    glm::mat4 world = parentWorld * localMatrix();

    if (m_mesh)
        m_mesh->draw(shaders, world, state);

    for (const auto &child : m_children)
        child->drawSubtree(shaders, world, state);
}

Bounds Node::bounds() const
{
    Bounds result;
    accumulateBounds(glm::mat4(1.0f), result);
    return result;
}

void Node::accumulateBounds(const glm::mat4 &toBoundsSpace, Bounds &bounds) const
{
    if (m_mesh && m_mesh->bounds().valid) {
        const Bounds &mb = m_mesh->bounds();
        for (int corner = 0; corner < 8; ++corner) {
            glm::vec3 p((corner & 1) ? mb.max.x : mb.min.x,
                        (corner & 2) ? mb.max.y : mb.min.y,
                        (corner & 4) ? mb.max.z : mb.min.z);
            bounds.expand(glm::vec3(toBoundsSpace * glm::vec4(p, 1.0f)));
        }
    }

    for (const auto &child : m_children)
        child->accumulateBounds(toBoundsSpace * child->localMatrix(), bounds);
}

} // namespace mly
