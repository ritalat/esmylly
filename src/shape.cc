#include "shape.hh"

#include "texture.hh"

#include "glad/gles2.h"
#include "glm/gtc/constants.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <stdexcept>
#include <tuple>
#include <vector>

namespace mly {

namespace {

// Checkerboard squares are this many units across; the texture holds 2x2 of them
constexpr float checkerSquare = 0.5f;
constexpr float uvPerUnit = 1.0f / (2.0f * checkerSquare);
constexpr int checkerTextureSize = 128;

// Around a sphere or capsule, and from its equator to either pole
constexpr int roundSegments = 32;
constexpr int hemisphereRings = 8;

struct Vertex
{
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 texCoord;
    glm::vec4 tangent;
};
static_assert(sizeof(Vertex) == 12 * sizeof(float), "Vertex must be tightly packed");

struct MeshData
{
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
};

// dPdu and dPdv point along increasing u and v on the surface. The tangent follows the convention of the ones
// generated for glTF primitives (see generateTangents in himmeli.cc): the shader's cross(N, T) * w points along
// -dP/dv, so a normal map works the same on a shape as on a glTF asset
Vertex makeVertex(const glm::vec3 &position, const glm::vec3 &normal, const glm::vec2 &texCoord,
                  const glm::vec3 &dPdu, const glm::vec3 &dPdv)
{
    glm::vec3 t = glm::normalize(dPdu);
    float w = glm::dot(glm::cross(normal, t), dPdv) > 0.0f ? -1.0f : 1.0f;
    return {position, normal, texCoord, glm::vec4(t, w)};
}

// A rectangle facing normal, spanning +-halfU along uAxis and +-halfV along vAxis, with texture coordinates in
// units from its center. uAxis x vAxis must be the normal, so that it winds counter-clockwise seen from the front
void addQuad(MeshData &mesh, const glm::vec3 &center, const glm::vec3 &normal,
             const glm::vec3 &uAxis, float halfU, const glm::vec3 &vAxis, float halfV)
{
    uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
    const glm::vec2 corners[4] = {{-1.0f, -1.0f}, {1.0f, -1.0f}, {1.0f, 1.0f}, {-1.0f, 1.0f}};
    for (const glm::vec2 &corner : corners) {
        glm::vec2 offset = corner * glm::vec2(halfU, halfV);
        mesh.vertices.push_back(makeVertex(center + uAxis * offset.x + vAxis * offset.y, normal,
                                           offset * uvPerUnit, uAxis, vAxis));
    }
    for (uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u})
        mesh.indices.push_back(base + i);
}

MeshData boxMesh(const glm::vec3 &h)
{
    const glm::vec3 x(1.0f, 0.0f, 0.0f), y(0.0f, 1.0f, 0.0f), z(0.0f, 0.0f, 1.0f);
    MeshData mesh;
    addQuad(mesh, x * h.x, x, -z, h.z, y, h.y);
    addQuad(mesh, -x * h.x, -x, z, h.z, y, h.y);
    addQuad(mesh, y * h.y, y, x, h.x, -z, h.z);
    addQuad(mesh, -y * h.y, -y, x, h.x, z, h.z);
    addQuad(mesh, z * h.z, z, x, h.x, y, h.y);
    addQuad(mesh, -z * h.z, -z, -x, h.x, y, h.y);
    return mesh;
}

MeshData planeMesh(const glm::vec2 &h)
{
    MeshData mesh;
    addQuad(mesh, glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f), h.x,
            glm::vec3(0.0f, 0.0f, -1.0f), h.y);
    return mesh;
}

// A sphere (halfHeight 0) or a Y axis capsule, as a latitude/longitude grid whose rings run from the bottom pole
// to the top one. A capsule's two hemispheres are 2 * halfHeight apart, joined by the cylinder between their
// equator rings.
MeshData roundMesh(float radius, float halfHeight)
{
    const float pi = glm::pi<float>();

    // theta is the polar angle from -Y; arc is the profile's length from the bottom pole up to the ring
    struct Ring
    {
        float theta;
        float centerY;
        float arc;
    };
    std::vector<Ring> rings;
    if (halfHeight > 0.0f) {
        for (int k = 0; k <= hemisphereRings; ++k) {
            float theta = 0.5f * pi * static_cast<float>(k) / hemisphereRings;
            rings.push_back({theta, -halfHeight, theta * radius});
        }
        for (int k = 0; k <= hemisphereRings; ++k) {
            float theta = 0.5f * pi * (1.0f + static_cast<float>(k) / hemisphereRings);
            rings.push_back({theta, halfHeight, theta * radius + 2.0f * halfHeight});
        }
    } else {
        for (int k = 0; k <= 2 * hemisphereRings; ++k) {
            float theta = pi * static_cast<float>(k) / (2 * hemisphereRings);
            rings.push_back({theta, 0.0f, theta * radius});
        }
    }

    // A whole number of texture repeats around, so the checkerboard has no seam, with v on the same scale so the
    // squares are square at the equator
    float circumference = 2.0f * pi * radius;
    float repeatsAround = std::max(1.0f, std::round(circumference * uvPerUnit));
    float uvPerArc = repeatsAround / circumference;

    MeshData mesh;
    const size_t last = rings.size() - 1;
    for (size_t i = 0; i <= last; ++i) {
        const Ring &ring = rings[i];
        // Exact at the poles, where sin(pi) in floats would leave the top pole's ring a hair open
        float sinTheta = (i == 0 || i == last) ? 0.0f : std::sin(ring.theta);
        float cosTheta = i == 0 ? 1.0f : i == last ? -1.0f : std::cos(ring.theta);

        // A pole's vertices coincide, each the tip of one column's triangle (the column after it at the bottom,
        // before it at the top, see the indices below), so they're given the middle of that column's u
        float columnOffset = i == 0 ? 0.5f : i == last ? -0.5f : 0.0f;

        for (int j = 0; j <= roundSegments; ++j) {
            float phi = 2.0f * pi * (static_cast<float>(j) + columnOffset) / roundSegments;
            float sinPhi = std::sin(phi), cosPhi = std::cos(phi);

            glm::vec3 normal(sinTheta * sinPhi, -cosTheta, sinTheta * cosPhi);
            glm::vec3 position = radius * normal + glm::vec3(0.0f, ring.centerY, 0.0f);
            glm::vec2 texCoord(phi / (2.0f * pi) * repeatsAround, ring.arc * uvPerArc);
            glm::vec3 dPdu(cosPhi, 0.0f, -sinPhi);
            glm::vec3 dPdv(cosTheta * sinPhi, sinTheta, cosTheta * cosPhi);
            mesh.vertices.push_back(makeVertex(position, normal, texCoord, dPdu, dPdv));
        }
    }

    // Quad (a, b, c, d) has a and b on ring i, d and c above them on ring i + 1, b and c one column further
    // around; at the poles one of its triangles has no area and is left out
    const uint32_t columns = roundSegments + 1;
    for (size_t i = 0; i < last; ++i) {
        for (uint32_t j = 0; j < roundSegments; ++j) {
            uint32_t a = static_cast<uint32_t>(i) * columns + j;
            uint32_t b = a + 1;
            uint32_t d = a + columns;
            uint32_t c = d + 1;
            if (i != 0)
                mesh.indices.insert(mesh.indices.end(), {a, b, c});
            if (i + 1 != last)
                mesh.indices.insert(mesh.indices.end(), {a, c, d});
        }
    }

    return mesh;
}

// Looks a GL resource up in a cache of weak references, creating it if it's missing or has been freed. Being weak,
// the cache never keeps a resource alive: each is freed with the last shape using it, rather than at exit when
// the GL context is already gone.
template <typename Key, typename T, typename Create>
std::shared_ptr<T> lookUpOrCreate(std::map<Key, std::weak_ptr<T>> &cache, const Key &key, Create create)
{
    auto it = cache.find(key);
    if (it != cache.end()) {
        if (std::shared_ptr<T> resource = it->second.lock())
            return resource;
    }

    // Forget whatever else has been freed meanwhile
    for (auto i = cache.begin(); i != cache.end();)
        i = i->second.expired() ? cache.erase(i) : std::next(i);

    std::shared_ptr<T> resource = create();
    cache[key] = resource;
    return resource;
}

uint8_t colorByte(float c)
{
    // NaN to 0, like any other out of range value is clamped
    return static_cast<uint8_t>(std::lround((c > 0.0f ? std::min(c, 1.0f) : 0.0f) * 255.0f));
}

std::shared_ptr<Texture> checkerTexture(const Checkerboard &checker)
{
    using Key = std::array<uint8_t, 6>;
    static std::map<Key, std::weak_ptr<Texture>> cache;

    const Key key = {colorByte(checker.color1.r), colorByte(checker.color1.g), colorByte(checker.color1.b),
                     colorByte(checker.color2.r), colorByte(checker.color2.g), colorByte(checker.color2.b)};

    return lookUpOrCreate(cache, key, [&key]() {
        const int half = checkerTextureSize / 2;
        std::vector<unsigned char> pixels;
        pixels.reserve(checkerTextureSize * checkerTextureSize * 4);
        for (int y = 0; y < checkerTextureSize; ++y) {
            for (int x = 0; x < checkerTextureSize; ++x) {
                size_t color = (x < half) == (y < half) ? 0 : 3;
                pixels.insert(pixels.end(), {key[color], key[color + 1], key[color + 2], 255});
            }
        }

        auto texture = std::make_shared<Texture>(checkerTextureSize, checkerTextureSize, 4, pixels.data());
        // The squares' edges lie on texel boundaries, so nearest magnification keeps them sharp up close
        texture->filtering(GL_NEAREST, GL_LINEAR_MIPMAP_LINEAR);
        return texture;
    });
}

bool positiveFinite(float v)
{
    return v > 0.0f && std::isfinite(v);
}

const char *kindName(Shape::Kind kind)
{
    switch (kind) {
        case Shape::Kind::Box:
            return "box";
        case Shape::Kind::Sphere:
            return "sphere";
        case Shape::Kind::Capsule:
            return "capsule";
        case Shape::Kind::Plane:
            return "plane";
    }
    return "shape";
}

} // namespace

// GPU geometry shared by every shape of one kind and set of dimensions
struct Shape::Geometry
{
    Geometry(const MeshData &data, const glm::vec3 &halfExtents);
    ~Geometry();
    Geometry(const Geometry &) = delete;
    Geometry &operator=(const Geometry &) = delete;

    unsigned int vao;
    unsigned int vbo;
    unsigned int ibo;
    unsigned int indexCount;
    Bounds bounds;
};

Shape::Geometry::Geometry(const MeshData &data, const glm::vec3 &halfExtents):
    vao(0),
    vbo(0),
    ibo(0),
    indexCount(static_cast<unsigned int>(data.indices.size()))
{
    bounds.expand(-halfExtents);
    bounds.expand(halfExtents);

    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);

    vbo = createGLBuffer(GL_ARRAY_BUFFER, data.vertices.data(), data.vertices.size() * sizeof(Vertex));
    const int stride = static_cast<int>(sizeof(Vertex));
    setVertexAttrib(0, 3, GL_FLOAT, false, stride, offsetof(Vertex, position));
    setVertexAttrib(1, 3, GL_FLOAT, false, stride, offsetof(Vertex, normal));
    setVertexAttrib(2, 2, GL_FLOAT, false, stride, offsetof(Vertex, texCoord));
    setVertexAttrib(3, 4, GL_FLOAT, false, stride, offsetof(Vertex, tangent));

    // Created while the VAO is bound, so the VAO keeps it as its index buffer
    ibo = createGLBuffer(GL_ELEMENT_ARRAY_BUFFER, data.indices.data(), data.indices.size() * sizeof(uint32_t));

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

Shape::Geometry::~Geometry()
{
    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(1, &vbo);
    glDeleteBuffers(1, &ibo);
}

std::shared_ptr<const Shape::Geometry> Shape::sharedGeometry(Kind kind, const glm::vec3 &halfExtents, float radius,
                                                             float halfHeight)
{
    using Key = std::tuple<Kind, float, float, float, float, float>;
    static std::map<Key, std::weak_ptr<const Geometry>> cache;

    const Key key(kind, halfExtents.x, halfExtents.y, halfExtents.z, radius, halfHeight);
    return lookUpOrCreate(cache, key, [&]() {
        MeshData data;
        switch (kind) {
            case Kind::Box:
                data = boxMesh(halfExtents);
                break;
            case Kind::Sphere:
                data = roundMesh(radius, 0.0f);
                break;
            case Kind::Capsule:
                data = roundMesh(radius, halfHeight);
                break;
            case Kind::Plane:
                data = planeMesh(glm::vec2(halfExtents.x, halfExtents.z));
                break;
        }
        return std::make_shared<const Geometry>(data, halfExtents);
    });
}

// Material constants, the same for every shape
struct Shape::Material
{
    Material();
    ~Material();
    Material(const Material &) = delete;
    Material &operator=(const Material &) = delete;

    unsigned int ubo;
};

Shape::Material::Material():
    ubo(0)
{
    MaterialUBO materialData {
        .colorFactor = glm::vec4(1.0f),
        .normalScale = 1.0f,
        .shininess = 32.0f
    };
    ubo = createGLBuffer(GL_UNIFORM_BUFFER, &materialData, sizeof(materialData));
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

Shape::Material::~Material()
{
    glDeleteBuffers(1, &ubo);
}

std::shared_ptr<const Shape::Material> Shape::sharedMaterial()
{
    // Weak like the geometry and texture caches, so it's freed with the last shape
    static std::weak_ptr<const Material> cache;

    std::shared_ptr<const Material> material = cache.lock();
    if (!material) {
        material = std::make_shared<const Material>();
        cache = material;
    }
    return material;
}

Shape::Shape(Kind kind, const glm::vec3 &halfExtents, float radius, float halfHeight, const Checkerboard &checker):
    Node(kindName(kind)),
    m_kind(kind),
    m_halfExtents(halfExtents),
    m_radius(radius),
    m_halfHeight(halfHeight),
    m_geometry(sharedGeometry(kind, halfExtents, radius, halfHeight)),
    m_texture(checkerTexture(checker)),
    m_material(sharedMaterial())
{
    Prim prim;
    prim.vao = m_geometry->vao;
    prim.indexCount = m_geometry->indexCount;
    prim.indexByteOffset = 0;
    prim.indexComponentType = GL_UNSIGNED_INT;
    prim.colorTexture = m_texture.get();
    prim.normalTexture = nullptr;
    prim.materialUBO = m_material->ubo;
    prim.caps = CAP_A_POSITION | CAP_A_NORMAL | CAP_A_TEXCOORD | CAP_T_COLOR;
    m_mesh.addPrim(prim, m_geometry->bounds);
    setMesh(&m_mesh);
}

Shape::~Shape()
{
}

std::unique_ptr<Shape> Shape::box(const glm::vec3 &halfExtents, const Checkerboard &checker)
{
    if (!positiveFinite(halfExtents.x) || !positiveFinite(halfExtents.y) || !positiveFinite(halfExtents.z))
        throw std::invalid_argument("Shape::box half extents must be positive and finite");
    return std::unique_ptr<Shape>(new Shape(Kind::Box, halfExtents, 0.0f, 0.0f, checker));
}

std::unique_ptr<Shape> Shape::sphere(float radius, const Checkerboard &checker)
{
    if (!positiveFinite(radius))
        throw std::invalid_argument("Shape::sphere radius must be positive and finite");
    return std::unique_ptr<Shape>(new Shape(Kind::Sphere, glm::vec3(radius), radius, 0.0f, checker));
}

std::unique_ptr<Shape> Shape::capsule(float radius, float halfHeight, const Checkerboard &checker)
{
    if (!positiveFinite(radius) || !(halfHeight >= 0.0f) || !std::isfinite(halfHeight))
        throw std::invalid_argument("Shape::capsule radius must be positive and its half height non-negative, both finite");
    return std::unique_ptr<Shape>(new Shape(Kind::Capsule, glm::vec3(radius, halfHeight + radius, radius), radius,
                                            halfHeight, checker));
}

std::unique_ptr<Shape> Shape::plane(const glm::vec2 &halfExtents, const Checkerboard &checker)
{
    if (!positiveFinite(halfExtents.x) || !positiveFinite(halfExtents.y))
        throw std::invalid_argument("Shape::plane half extents must be positive and finite");
    return std::unique_ptr<Shape>(new Shape(Kind::Plane, glm::vec3(halfExtents.x, 0.0f, halfExtents.y), 0.0f, 0.0f,
                                            checker));
}

Shape::Kind Shape::kind() const
{
    return m_kind;
}

glm::vec3 Shape::halfExtents() const
{
    return m_halfExtents;
}

float Shape::radius() const
{
    return m_radius;
}

float Shape::halfHeight() const
{
    return m_halfHeight;
}

} // namespace mly
