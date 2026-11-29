#include "himmeli.hh"

#include "path.hh"
#include "shader.hh"
#include "texture.hh"

#include "glad/gles2.h"
#define GLM_ENABLE_EXPERIMENTAL
#include "glm/glm.hpp"
#include "glm/gtc/matrix_transform.hpp"
#include "glm/gtc/quaternion.hpp"
#include "glm/gtx/matrix_decompose.hpp"
#include "tiny_gltf.h"

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#define DEBUG_HIMMELI 0

#if DEBUG_HIMMELI
    #define DEBUG_LOG(...) fprintf(stderr, __VA_ARGS__)
#else
    #define DEBUG_LOG(...) ((void)0)
#endif

Node::Node(std::string name, int meshIndex):
    m_scale(1.0f),
    m_rotate(1.0f),
    m_translate(1.0f),
    m_name(std::move(name)),
    m_meshIndex(meshIndex),
    m_parent(nullptr)
{
}

Node::~Node()
{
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

void Node::addChild(std::unique_ptr<Node> child)
{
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

int Node::meshIndex() const
{
    return m_meshIndex;
}

std::string_view Node::name() const
{
    return m_name;
}

namespace {

unsigned int componentTypeToGL(int componentType)
{
    switch (componentType) {
        case TINYGLTF_COMPONENT_TYPE_BYTE:
            return GL_BYTE;
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
            return GL_UNSIGNED_BYTE;
        case TINYGLTF_COMPONENT_TYPE_SHORT:
            return GL_SHORT;
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
            return GL_UNSIGNED_SHORT;
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT:
            return GL_UNSIGNED_INT;
        case TINYGLTF_COMPONENT_TYPE_FLOAT:
            return GL_FLOAT;
        default:
            throw std::runtime_error("Unsupported glTF vertex attribute component type");
    }
}

int getAccessorIndex(const tinygltf::Model &gltfModel, const tinygltf::Primitive &prim,
                                          const char *attribute)
{
    auto it = prim.attributes.find(attribute);
    if (it == prim.attributes.end())
        return -1;

    const tinygltf::Accessor &accessor = gltfModel.accessors[static_cast<size_t>(it->second)];
    if (accessor.bufferView < 0)
        throw std::runtime_error(std::string("glTF accessor for ") + attribute + " has no bufferView");
    if (accessor.sparse.isSparse)
        throw std::runtime_error(std::string("glTF sparse accessors are not supported (") + attribute + ")");

    return it->second;
}

// CPU-side read access to an accessor's elements, for data that has to be processed at load
// time rather than handed to GL as-is
struct AccessorData
{
    const unsigned char *data;
    size_t stride;
    size_t count;

    const unsigned char *operator[](size_t i) const { return data + i * stride; }
};

AccessorData accessorData(const tinygltf::Model &gltfModel, const tinygltf::Accessor &acc)
{
    const tinygltf::BufferView &view = gltfModel.bufferViews[static_cast<size_t>(acc.bufferView)];
    const tinygltf::Buffer &buffer = gltfModel.buffers[static_cast<size_t>(view.buffer)];

    int stride = acc.ByteStride(view);
    if (stride <= 0)
        throw std::runtime_error("glTF accessor has an invalid byte stride");

    size_t elementSize = static_cast<size_t>(tinygltf::GetComponentSizeInBytes(static_cast<uint32_t>(acc.componentType))
                                             * tinygltf::GetNumComponentsInType(static_cast<uint32_t>(acc.type)));
    size_t begin = view.byteOffset + acc.byteOffset;
    if (acc.count > 0 && begin + (acc.count - 1) * static_cast<size_t>(stride) + elementSize > buffer.data.size())
        throw std::runtime_error("glTF accessor reads past the end of its buffer");

    return {buffer.data.data() + begin, static_cast<size_t>(stride), acc.count};
}

glm::vec3 readVec3(const AccessorData &data, size_t i)
{
    glm::vec3 v;
    memcpy(&v, data[i], sizeof(v));
    return v;
}

glm::vec2 readTexCoord(const AccessorData &data, int componentType, size_t i)
{
    switch (componentType) {
        case TINYGLTF_COMPONENT_TYPE_FLOAT: {
            glm::vec2 v;
            memcpy(&v, data[i], sizeof(v));
            return v;
        }
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
            return glm::vec2(data[i][0], data[i][1]) / 255.0f;
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: {
            uint16_t v[2];
            memcpy(v, data[i], sizeof(v));
            return glm::vec2(v[0], v[1]) / 65535.0f;
        }
        default:
            throw std::runtime_error("Unsupported glTF TEXCOORD_0 component type");
    }
}

uint32_t readIndex(const AccessorData &data, int componentType, size_t i)
{
    switch (componentType) {
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
            return data[i][0];
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: {
            uint16_t v;
            memcpy(&v, data[i], sizeof(v));
            return v;
        }
        default: {
            uint32_t v;
            memcpy(&v, data[i], sizeof(v));
            return v;
        }
    }
}

// Uses the same per-triangle tangent as the old normalmap.cc sample, but summed over every triangle sharing
// an indexed vertex and then orthogonalized against that vertex's normal. Not MikkTSpace like what glTF wants
std::vector<glm::vec4> generateTangents(const tinygltf::Model &gltfModel, const tinygltf::Primitive &prim)
{
    const tinygltf::Accessor &texAcc = gltfModel.accessors[static_cast<size_t>(prim.attributes.at("TEXCOORD_0"))];
    const tinygltf::Accessor &idxAcc = gltfModel.accessors[static_cast<size_t>(prim.indices)];

    AccessorData positions = accessorData(gltfModel, gltfModel.accessors[static_cast<size_t>(prim.attributes.at("POSITION"))]);
    AccessorData normals = accessorData(gltfModel, gltfModel.accessors[static_cast<size_t>(prim.attributes.at("NORMAL"))]);
    AccessorData texCoords = accessorData(gltfModel, texAcc);
    AccessorData indices = accessorData(gltfModel, idxAcc);

    size_t vertexCount = positions.count;
    if (normals.count != vertexCount || texCoords.count != vertexCount)
        throw std::runtime_error("glTF primitive's vertex attributes have differing counts");

    std::vector<glm::vec3> tangentSums(vertexCount, glm::vec3(0.0f));
    std::vector<glm::vec3> bitangentSums(vertexCount, glm::vec3(0.0f));

    for (size_t i = 0; i + 2 < indices.count; i += 3) {
        uint32_t v[3];
        glm::vec3 pos[3];
        glm::vec2 uv[3];
        for (int k = 0; k < 3; ++k) {
            v[k] = readIndex(indices, idxAcc.componentType, i + static_cast<size_t>(k));
            if (v[k] >= vertexCount)
                throw std::runtime_error("glTF primitive has an out of range vertex index");
            pos[k] = readVec3(positions, v[k]);
            uv[k] = readTexCoord(texCoords, texAcc.componentType, v[k]);
        }

        glm::vec3 edge1 = pos[1] - pos[0];
        glm::vec3 edge2 = pos[2] - pos[0];
        glm::vec2 deltaUV1 = uv[1] - uv[0];
        glm::vec2 deltaUV2 = uv[2] - uv[0];

        float det = deltaUV1.x * deltaUV2.y - deltaUV2.x * deltaUV1.y;
        if (det == 0.0f)
            continue; // No UV area, so no tangent direction to derive from this triangle

        float f = 1.0f / det;
        glm::vec3 tangent = f * (deltaUV2.y * edge1 - deltaUV1.y * edge2);
        glm::vec3 bitangent = f * (deltaUV1.x * edge2 - deltaUV2.x * edge1);

        // Weight triangles equally, so ones with a nearly degenerate UV mapping (and thus huge
        // dP/du) don't swamp their neighbours
        float tangentLen = glm::length(tangent);
        float bitangentLen = glm::length(bitangent);
        if (!std::isfinite(tangentLen) || !std::isfinite(bitangentLen) || tangentLen == 0.0f || bitangentLen == 0.0f)
            continue;

        for (int k = 0; k < 3; ++k) {
            tangentSums[v[k]] += tangent / tangentLen;
            bitangentSums[v[k]] += bitangent / bitangentLen;
        }
    }

    std::vector<glm::vec4> tangents(vertexCount);
    for (size_t i = 0; i < vertexCount; ++i) {
        glm::vec3 n = glm::normalize(readVec3(normals, i));
        glm::vec3 t = tangentSums[i] - n * glm::dot(n, tangentSums[i]);

        // Unused vertex or no usable UVs: any direction perpendicular to the normal will do
        if (!(glm::length(t) > 1e-6f))
            t = glm::cross(n, std::fabs(n.x) < 0.9f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f));
        t = glm::normalize(t);

        // glTF's v texture axis points down the image while its normal maps' +Y (green) points up,
        // so the shader's reconstructed bitangent cross(N, T) * w must point along -dP/dv
        float w = glm::dot(glm::cross(n, t), bitangentSums[i]) > 0.0f ? -1.0f : 1.0f;
        tangents[i] = glm::vec4(t, w);
    }

    return tangents;
}

} // namespace

unsigned int Himmeli::bufferForView(const tinygltf::Model &gltfModel, int bufferViewIndex, unsigned int target)
{
    auto it = m_bufferViewBuffers.find(bufferViewIndex);
    if (it != m_bufferViewBuffers.end())
        return it->second;

    const tinygltf::BufferView &view = gltfModel.bufferViews[static_cast<size_t>(bufferViewIndex)];
    const tinygltf::Buffer &buffer = gltfModel.buffers[static_cast<size_t>(view.buffer)];

    unsigned int glBuf = createGLBuffer(target, buffer.data.data() + view.byteOffset,
                                        static_cast<size_t>(view.byteLength));

    m_glBuffers.push_back(glBuf);
    m_bufferViewBuffers[bufferViewIndex] = glBuf;
    return glBuf;
}

void Himmeli::setupAttrib(const tinygltf::Model &gltfModel, int location, int accessorIndex)
{
    const tinygltf::Accessor &acc = gltfModel.accessors[static_cast<size_t>(accessorIndex)];
    const tinygltf::BufferView &view = gltfModel.bufferViews[static_cast<size_t>(acc.bufferView)];

    glBindBuffer(GL_ARRAY_BUFFER, bufferForView(gltfModel, acc.bufferView, GL_ARRAY_BUFFER));
    setVertexAttrib(static_cast<unsigned int>(location),
                    tinygltf::GetNumComponentsInType(static_cast<uint32_t>(acc.type)),
                    componentTypeToGL(acc.componentType), acc.normalized,
                    acc.ByteStride(view), acc.byteOffset);
}

Texture *Himmeli::textureForImage(const tinygltf::Model &gltfModel, const tinygltf::Material &material,
                                  int textureIndex, int texCoord, const char *what)
{
    if (texCoord != 0)
        throw std::runtime_error("glTF material '" + material.name + "' " + what + " texture uses a TEXCOORD set other than 0");

    int imageIndex = gltfModel.textures[static_cast<size_t>(textureIndex)].source;
    if (imageIndex < 0)
        throw std::runtime_error("glTF material '" + material.name + "' " + what + " texture has no image source");

    auto cached = m_imageTextureCache.find(imageIndex);
    if (cached != m_imageTextureCache.end())
        return cached->second;

    const tinygltf::Image &image = gltfModel.images[static_cast<size_t>(imageIndex)];
    m_textures.push_back(std::make_unique<Texture>(image.width, image.height, image.component,
                                                   image.image.data()));
    m_imageTextureCache[imageIndex] = m_textures.back().get();
    return m_textures.back().get();
}

Texture *Himmeli::defaultTexture()
{
    if (!m_defaultTexture) {
        const unsigned char white[4] = { 255, 255, 255, 255 };
        m_textures.push_back(std::make_unique<Texture>(1, 1, 4, white));
        m_defaultTexture = m_textures.back().get();
    }
    return m_defaultTexture;
}

static const tinygltf::Material &getMaterial(const tinygltf::Model &gltfModel, int materialIndex)
{
    static const tinygltf::Material defaultMaterial;
    return materialIndex >= 0 ? gltfModel.materials[static_cast<size_t>(materialIndex)] : defaultMaterial;
}

unsigned int Himmeli::uboForMaterial(const tinygltf::Model &gltfModel, int materialIndex)
{
    auto cached = m_materialUBOs.find(materialIndex);
    if (cached != m_materialUBOs.end())
        return cached->second;

    const tinygltf::Material &material = getMaterial(gltfModel, materialIndex);
    glm::vec4 baseColorFactor(1.0f);
    const std::vector<double> &factor = material.pbrMetallicRoughness.baseColorFactor;
    if (factor.size() == 4) {
        glm::vec3 linear(factor[0], factor[1], factor[2]);
        baseColorFactor = glm::vec4(glm::pow(glm::max(linear, 0.0f), glm::vec3(1.0f / 2.2f)), factor[3]);
    }

    MaterialUBO materialData {
        .colorFactor = baseColorFactor,
        .normalScale = static_cast<float>(material.normalTexture.scale),
        .shininess = 32.0f
    };
    unsigned int ubo = createGLBuffer(GL_UNIFORM_BUFFER, &materialData, sizeof(materialData));
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
    m_glBuffers.push_back(ubo);
    m_materialUBOs[materialIndex] = ubo;
    return ubo;
}

void Himmeli::processMesh(const tinygltf::Model &gltfModel, int meshIndex)
{
    if (m_meshUploaded[static_cast<size_t>(meshIndex)])
        return;
    m_meshUploaded[static_cast<size_t>(meshIndex)] = true;
    DEBUG_LOG("  Processing mesh: %d\n", meshIndex);

    Mesh &mesh = m_meshes[static_cast<size_t>(meshIndex)];
    const tinygltf::Mesh &gltfMesh = gltfModel.meshes[static_cast<size_t>(meshIndex)];

    DEBUG_LOG("    Primitives: %lu\n", gltfMesh.primitives.size());

    if (!gltfMesh.weights.empty()) {
        DEBUG_LOG("    glTF morph targets are not supported\n");
        return;
    }

    size_t numPrims = gltfMesh.primitives.size();
    for (size_t i = 0; i < numPrims ; ++i) {
        DEBUG_LOG("    Processing primitive: %lu\n", i);

        const tinygltf::Primitive &gltfPrim = gltfMesh.primitives[i];
        ShaderCaps primCaps = 0;
        bool needTangents = false;

        // Unsupported features
        if (gltfPrim.mode != TINYGLTF_MODE_TRIANGLES) {
            DEBUG_LOG("      Only TRIANGLES glTF primitives are supported\n");
            continue;
        }
        if (gltfPrim.indices < 0) {
            DEBUG_LOG("      glTF primitive has no indices; non-indexed primitives are not supported\n");
            continue;
        }
        if (!gltfPrim.targets.empty()) {
            DEBUG_LOG("      glTF morph targets are not supported\n");
            continue;
        }
        if (gltfPrim.attributes.find("COLOR_0") != gltfPrim.attributes.end()) {
            DEBUG_LOG("      glTF vertex colors (COLOR_0) are not supported\n");
            continue;
        }
        if (gltfPrim.attributes.find("JOINTS_0") != gltfPrim.attributes.end() ||
            gltfPrim.attributes.find("WEIGHTS_0") != gltfPrim.attributes.end()) {
            DEBUG_LOG("      glTF skinning (JOINTS_0/WEIGHTS_0) is not supported\n");
            continue;
        }

        // Check supported attributes
        const int posIndex = getAccessorIndex(gltfModel, gltfPrim, "POSITION");
        if (posIndex < 0) {
            DEBUG_LOG("      glTF POSITION accessor missing\n");
            continue;
        }
        const tinygltf::Accessor &posAcc = gltfModel.accessors[static_cast<size_t>(posIndex)];
        if (posAcc.type != TINYGLTF_TYPE_VEC3 || posAcc.componentType != TINYGLTF_COMPONENT_TYPE_FLOAT) {
            DEBUG_LOG("      glTF POSITION accessor must be a float VEC3\n");
            continue;
        }
        // glTF requires min/max on POSITION accessors; tolerate files that omit them
        if (posAcc.minValues.size() == 3 && posAcc.maxValues.size() == 3) {
            Bounds &mb = m_meshBounds[static_cast<size_t>(meshIndex)];
            mb.expand(glm::vec3(posAcc.minValues[0], posAcc.minValues[1], posAcc.minValues[2]));
            mb.expand(glm::vec3(posAcc.maxValues[0], posAcc.maxValues[1], posAcc.maxValues[2]));
        }
        primCaps |= CAP_A_POSITION;

        const int normIndex = getAccessorIndex(gltfModel, gltfPrim, "NORMAL");
        if (normIndex < 0) {
            DEBUG_LOG("      glTF NORMAL accessor missing\n");
            continue;
        }
        const tinygltf::Accessor &normAcc = gltfModel.accessors[static_cast<size_t>(normIndex)];
        if (normAcc.type != TINYGLTF_TYPE_VEC3 || normAcc.componentType != TINYGLTF_COMPONENT_TYPE_FLOAT) {
            DEBUG_LOG("      glTF NORMAL accessor must be a float VEC3\n");
            continue;
        }
        primCaps |= CAP_A_NORMAL;

        const int texIndex = getAccessorIndex(gltfModel, gltfPrim, "TEXCOORD_0");
        if (texIndex >= 0) {
            const tinygltf::Accessor &texAcc = gltfModel.accessors[static_cast<size_t>(texIndex)];
            if (texAcc.type != TINYGLTF_TYPE_VEC2) {
                DEBUG_LOG("      glTF TEXCOORD_0 accessor must be a VEC2\n");
                continue;
            }
            if (texAcc.componentType != TINYGLTF_COMPONENT_TYPE_FLOAT && !texAcc.normalized) {
                DEBUG_LOG("      glTF TEXCOORD_0 accessor with an integer component type must be normalized\n");
                continue;
            }
            primCaps |= CAP_A_TEXCOORD;
        }

        const int tanIndex = getAccessorIndex(gltfModel, gltfPrim, "TANGENT");
        if (tanIndex >= 0) {
            const tinygltf::Accessor &tanAcc = gltfModel.accessors[static_cast<size_t>(tanIndex)];
            if (tanAcc.type != TINYGLTF_TYPE_VEC4 || tanAcc.componentType != TINYGLTF_COMPONENT_TYPE_FLOAT) {
                DEBUG_LOG("      glTF TANGENT accessor must be a float VEC4\n");
                continue;
            }
            primCaps |= CAP_A_TANGENT;
        }

        // Check indices
        const tinygltf::Accessor &idxAcc = gltfModel.accessors[static_cast<size_t>(gltfPrim.indices)];
        if (idxAcc.bufferView < 0) {
            DEBUG_LOG("      glTF indices accessor has no bufferView\n");
            continue;
        }
        if (idxAcc.sparse.isSparse) {
            DEBUG_LOG("      glTF sparse index accessors are not supported\n");
            continue;
        }
        if (idxAcc.type != TINYGLTF_TYPE_SCALAR) {
            DEBUG_LOG("      glTF indices accessor must be SCALAR\n");
            continue;
        }
        if (idxAcc.componentType != TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE &&
            idxAcc.componentType != TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT &&
            idxAcc.componentType != TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT) {
            DEBUG_LOG("      Unsupported glTF index component type\n");
            continue;
        }

        DEBUG_LOG("      Material: %d\n", gltfPrim.material);

        const tinygltf::Material &material = getMaterial(gltfModel, gltfPrim.material);
        const tinygltf::TextureInfo &baseColor = material.pbrMetallicRoughness.baseColorTexture;
        if (!(primCaps & CAP_A_TEXCOORD) && (baseColor.index >= 0 || material.normalTexture.index >= 0)) {
            DEBUG_LOG("      glTF TEXCOORD_0 accessor missing from a textured primitive\n");
            continue;
        }
        // Untextured prims get constant texcoords and use a 1x1 white texture so they can use the same shaders
        primCaps |= CAP_A_TEXCOORD;

        Texture *colorTexture = baseColor.index >= 0
            ? textureForImage(gltfModel, material, baseColor.index, baseColor.texCoord, "base color")
            : defaultTexture();
        primCaps |= CAP_T_COLOR;

        const tinygltf::NormalTextureInfo &normalInfo = material.normalTexture;
        Texture *normalTexture = normalInfo.index >= 0
            ? textureForImage(gltfModel, material, normalInfo.index, normalInfo.texCoord, "normal")
            : nullptr;

        if (normalTexture) {
            primCaps |= CAP_T_NORMAL;
            if (!(primCaps & CAP_A_TANGENT)) {
                needTangents = true;
                primCaps |= CAP_A_TANGENT;
            }
        }

        DEBUG_LOG("      ShaderCaps: %s\n", shaderCapStr(primCaps).data());

        // Prim supported
        Prim prim;
        glGenVertexArrays(1, &prim.vao);
        m_glVAOs.push_back(prim.vao);
        glBindVertexArray(prim.vao);

        setupAttrib(gltfModel, 0, posIndex);
        setupAttrib(gltfModel, 1, normIndex);
        if (texIndex >= 0)
            setupAttrib(gltfModel, 2, texIndex);

        if (tanIndex >= 0) {
            setupAttrib(gltfModel, 3, tanIndex);
        } else if (needTangents) {
            DEBUG_LOG("      Generating tangents...\n");
            std::vector<glm::vec4> tangents = generateTangents(gltfModel, gltfPrim);
            m_glBuffers.push_back(createGLBuffer(GL_ARRAY_BUFFER, tangents.data(), tangents.size() * sizeof(glm::vec4)));
            setVertexAttrib(3, 4, GL_FLOAT, false, 0, 0);
        }

        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, bufferForView(gltfModel, idxAcc.bufferView, GL_ELEMENT_ARRAY_BUFFER));

        glBindVertexArray(0);

        prim.indexCount = static_cast<unsigned int>(idxAcc.count);
        prim.indexByteOffset = static_cast<unsigned int>(idxAcc.byteOffset);
        prim.indexComponentType = componentTypeToGL(idxAcc.componentType);
        prim.colorTexture = colorTexture;
        prim.normalTexture = normalTexture;
        prim.materialUBO = uboForMaterial(gltfModel, gltfPrim.material);
        prim.caps = primCaps;

        mesh.addPrim(prim);
    }
}

std::unique_ptr<Node> Himmeli::buildNode(const tinygltf::Model &gltfModel, int nodeIndex)
{
    const tinygltf::Node &node = gltfModel.nodes[static_cast<size_t>(nodeIndex)];
    auto result = std::make_unique<Node>(node.name, node.mesh);

    glm::vec3 t(0.0f), s(1.0f);
    glm::quat r(1.0f, 0.0f, 0.0f, 0.0f);

    if (node.matrix.size() == 16) {
        glm::mat4 m;
        for (int c = 0; c < 4; ++c)
            for (int row = 0; row < 4; ++row)
                m[c][row] = static_cast<float>(node.matrix[static_cast<size_t>(c * 4 + row)]);

        glm::vec3 skew;
        glm::vec4 persp;
        if (!glm::decompose(m, s, r, t, skew, persp))
            throw std::runtime_error("glTF node '" + node.name + "' matrix is non-decomposable");
        if (glm::length(skew) > 1e-5f)
            throw std::runtime_error("glTF node '" + node.name + "' matrix has skew");
    } else {
        if (node.translation.size() == 3)
            t = glm::vec3(node.translation[0], node.translation[1], node.translation[2]);
        if (node.rotation.size() == 4)
            r = glm::quat(static_cast<float>(node.rotation[3]), static_cast<float>(node.rotation[0]),
                         static_cast<float>(node.rotation[1]), static_cast<float>(node.rotation[2]));
        if (node.scale.size() == 3)
            s = glm::vec3(node.scale[0], node.scale[1], node.scale[2]);
    }

    result->translate(t);
    result->rotate(r);
    result->scale(s);

    if (node.mesh >= 0)
        processMesh(gltfModel, node.mesh);

    for (int child : node.children)
        result->addChild(buildNode(gltfModel, child));

    return result;
}

Himmeli::Himmeli(std::string_view file):
    Node(std::string(file), -1),
    m_modelUBO(0),
    m_defaultTexture(nullptr)
{
    DEBUG_LOG("Loading glTF file: %s\n", file.data());

    Path modelPath = getPath(file);
    std::string pathStr = modelPath.string();

    std::string ext = modelPath.extension().string();
    for (char &c : ext)
        c = static_cast<char>(tolower(static_cast<unsigned char>(c)));

    tinygltf::TinyGLTF loader;
    tinygltf::Model gltfModel;
    std::string err, warn;

    bool ok = ext == ".glb" ? loader.LoadBinaryFromFile(&gltfModel, &err, &warn, pathStr)
                            : loader.LoadASCIIFromFile(&gltfModel, &err, &warn, pathStr);

    if (!warn.empty())
        fprintf(stderr, "tinygltf warn: %s\n", warn.c_str());

    if (!ok)
        throw std::runtime_error("tinygltf err: " + err);

    if (gltfModel.scenes.empty())
        throw std::runtime_error("glTF file has no scenes: " + modelPath.string());

    const tinygltf::Scene &scene =
        gltfModel.scenes[static_cast<size_t>(gltfModel.defaultScene >= 0 ? gltfModel.defaultScene : 0)];

    m_meshes.resize(gltfModel.meshes.size());
    m_meshUploaded.assign(gltfModel.meshes.size(), false);
    m_meshBounds.assign(gltfModel.meshes.size(), Bounds{});

    DEBUG_LOG("  Nodes: %lu\n", gltfModel.nodes.size());
    DEBUG_LOG("  Meshes: %lu\n", gltfModel.meshes.size());
    DEBUG_LOG("  Materials: %lu\n", gltfModel.materials.size());

    glGenBuffers(1, &m_modelUBO);
    glBindBuffer(GL_UNIFORM_BUFFER, m_modelUBO);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(ModelUBO), NULL, GL_DYNAMIC_DRAW);

    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    // GL objects are created while the node tree is built, and the destructor doesn't run if the
    // constructor throws, so release them here before letting the error through
    try {
        for (int nodeIndex : scene.nodes)
            addChild(buildNode(gltfModel, nodeIndex));
    } catch (...) {
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        releaseGL();
        throw;
    }

    if (m_glVAOs.empty())
        throw std::runtime_error("Failed to load glTF file: " + std::string(file));
}

Himmeli::~Himmeli()
{
    releaseGL();
}

void Himmeli::releaseGL()
{
    for (unsigned int vao : m_glVAOs)
        glDeleteVertexArrays(1, &vao);
    m_glVAOs.clear();

    for (unsigned int buf : m_glBuffers)
        glDeleteBuffers(1, &buf);
    m_glBuffers.clear();
    m_bufferViewBuffers.clear();

    if (m_modelUBO)
        glDeleteBuffers(1, &m_modelUBO);
}

void Himmeli::accumulateBounds(const Node &node, const glm::mat4 &parentWorld, Bounds &bounds) const
{
    glm::mat4 world = parentWorld * node.localMatrix();

    if (node.meshIndex() >= 0) {
        const Bounds &mb = m_meshBounds[static_cast<size_t>(node.meshIndex())];
        if (mb.valid) {
            for (int corner = 0; corner < 8; ++corner) {
                glm::vec3 p((corner & 1) ? mb.max.x : mb.min.x,
                            (corner & 2) ? mb.max.y : mb.min.y,
                            (corner & 4) ? mb.max.z : mb.min.z);
                bounds.expand(glm::vec3(world * glm::vec4(p, 1.0f)));
            }
        }
    }

    for (const auto &child : node.children())
        accumulateBounds(*child, world, bounds);
}

Bounds Himmeli::bounds() const
{
    Bounds result;
    for (const auto &child : children())
        accumulateBounds(*child, glm::mat4(1.0f), result);
    return result;
}

void Himmeli::drawSubtree(ShaderSet &shaders, const Node &node, const glm::mat4 &parentWorld, GLRenderState &state) const
{
    glm::mat4 world = parentWorld * node.localMatrix();

    if (node.meshIndex() >= 0)
        m_meshes[static_cast<size_t>(node.meshIndex())].draw(shaders, world, state);

    for (const auto &child : node.children())
        drawSubtree(shaders, *child, world, state);
}

void Himmeli::draw(ShaderSet &shaders)
{
    glBindBufferBase(GL_UNIFORM_BUFFER, 2, m_modelUBO);

    GLRenderState state {
        .boundVAO = 0,
        .modelUBO = m_modelUBO,
        .boundMaterialUBO = 0,
        .boundShader = nullptr
    };

    for (const auto &child : children())
        drawSubtree(shaders, *child, localMatrix(), state);
}
