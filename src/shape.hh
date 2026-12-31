#pragma once

#include "api_decl.hh"
#include "model.hh"
#include "node.hh"

#include "glm/glm.hpp"

#include <memory>

namespace mly {

class Texture;

struct Checkerboard
{
    glm::vec3 color1 = glm::vec3(0.8f);
    glm::vec3 color2 = glm::vec3(0.45f);
};

class MYLLY_API Shape : public Node
{
public:
    enum class Kind
    {
        Box,
        Sphere,
        Capsule, // Along the Y axis
        Plane    // In the XZ plane, facing +Y; one-sided
    };

    static std::unique_ptr<Shape> box(const glm::vec3 &halfExtents, const Checkerboard &checker = {});
    static std::unique_ptr<Shape> sphere(float radius, const Checkerboard &checker = {});
    // The hemispheres' centers are at y = -halfHeight and y = +halfHeight
    static std::unique_ptr<Shape> capsule(float radius, float halfHeight, const Checkerboard &checker = {});
    static std::unique_ptr<Shape> plane(const glm::vec2 &halfExtents, const Checkerboard &checker = {});

    ~Shape() override;

    Kind kind() const;
    // Of the shape's bounding box, for every kind: a plane's y is 0, a capsule's y is halfHeight + radius
    glm::vec3 halfExtents() const;
    // Spheres and capsules only, 0 for the other kinds
    float radius() const;
    // Capsules only, 0 for the other kinds
    float halfHeight() const;

private:
    struct Geometry;
    struct Material;

    Shape(Kind kind, const glm::vec3 &halfExtents, float radius, float halfHeight, const Checkerboard &checker);
    static std::shared_ptr<const Geometry> sharedGeometry(Kind kind, const glm::vec3 &halfExtents, float radius,
                                                          float halfHeight);
    static std::shared_ptr<const Material> sharedMaterial();

    Kind m_kind;
    glm::vec3 m_halfExtents;
    float m_radius;
    float m_halfHeight;
    std::shared_ptr<const Geometry> m_geometry;
    std::shared_ptr<Texture> m_texture;
    std::shared_ptr<const Material> m_material;
    Mesh m_mesh;
};

} // namespace mly
