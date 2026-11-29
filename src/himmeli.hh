#pragma once

#include "api_decl.hh"
#include "model.hh"
#include "shader.hh"
#include "shader_set.hh"
#include "texture.hh"

#include "glm/glm.hpp"
#include "glm/gtc/quaternion.hpp"

#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace tinygltf {
    class Model;
    struct Material;
}

// Axis-aligned bounding box; min/max are meaningless unless valid
struct Bounds
{
    glm::vec3 min = glm::vec3(0.0f);
    glm::vec3 max = glm::vec3(0.0f);
    bool valid = false;

    void expand(const glm::vec3 &p)
    {
        min = valid ? glm::min(min, p) : p;
        max = valid ? glm::max(max, p) : p;
        valid = true;
    }
};

class MYLLY_API Node
{
public:
    Node(std::string name, int meshIndex);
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

    void addChild(std::unique_ptr<Node> child);
    const std::vector<std::unique_ptr<Node>> &children() const;
    Node *parent() const;
    int meshIndex() const;
    std::string_view name() const;

protected:
    glm::mat4 m_scale;
    glm::mat4 m_rotate;
    glm::mat4 m_translate;

private:
    std::string m_name;
    int m_meshIndex;
    Node *m_parent;
    std::vector<std::unique_ptr<Node>> m_children;
};

class MYLLY_API Himmeli : public Node
{
public:
    // Throws on load failure, without leaking any GL objects
    Himmeli(std::string_view file);
    virtual ~Himmeli();
    void draw(ShaderSet &shaders);
    // Bounds of the scene's meshes in this node's own space (the glTF node transforms are applied, this
    // node's own transform isn't), from the POSITION accessors' min/max
    Bounds bounds() const;
private:
    unsigned int bufferForView(const tinygltf::Model &gltfModel, int bufferViewIndex, unsigned int target);
    void setupAttrib(const tinygltf::Model &gltfModel, int location, int accessorIndex);
    Texture *textureForImage(const tinygltf::Model &gltfModel, const tinygltf::Material &material,
                             int textureIndex, int texCoord, const char *what);
    Texture *defaultTexture();
    void processMesh(const tinygltf::Model &gltfModel, int meshIndex);
    unsigned int uboForMaterial(const tinygltf::Model &gltfModel, int materialIndex);
    std::unique_ptr<Node> buildNode(const tinygltf::Model &gltfModel, int nodeIndex);
    void drawSubtree(ShaderSet &shaders, const Node &node, const glm::mat4 &parentWorld, GLRenderState &state) const;
    void accumulateBounds(const Node &node, const glm::mat4 &parentWorld, Bounds &bounds) const;
    void releaseGL();

    unsigned int m_modelUBO;
    std::unordered_map<int, unsigned int> m_bufferViewBuffers;
    std::unordered_map<int, unsigned int> m_materialUBOs;
    std::vector<unsigned int> m_glBuffers;
    std::vector<unsigned int> m_glVAOs;
    std::vector<Mesh> m_meshes;
    std::vector<bool> m_meshUploaded;
    std::vector<Bounds> m_meshBounds;
    std::unordered_map<int, Texture *> m_imageTextureCache;
    std::vector<std::unique_ptr<Texture>> m_textures;
    Texture *m_defaultTexture;
};
