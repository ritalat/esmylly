#pragma once

#include "api_decl.hh"
#include "model.hh"
#include "node.hh"
#include "shader.hh"
#include "shader_set.hh"
#include "texture.hh"

#include <memory>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace tinygltf {
    class Model;
    struct Material;
}

namespace mly {

class MYLLY_API Himmeli : public Node
{
public:
    Himmeli(std::string_view file);
    virtual ~Himmeli();

private:
    unsigned int bufferForView(const tinygltf::Model &gltfModel, int bufferViewIndex, unsigned int target);
    void setupAttrib(const tinygltf::Model &gltfModel, int location, int accessorIndex);
    Texture *textureForImage(const tinygltf::Model &gltfModel, const tinygltf::Material &material,
                             int textureIndex, int texCoord, const char *what);
    Texture *defaultTexture();
    void processMesh(const tinygltf::Model &gltfModel, int meshIndex);
    unsigned int uboForMaterial(const tinygltf::Model &gltfModel, int materialIndex);
    std::unique_ptr<Node> buildNode(const tinygltf::Model &gltfModel, int nodeIndex);
    void releaseGL();

    std::unordered_map<int, unsigned int> m_bufferViewBuffers;
    std::unordered_map<int, unsigned int> m_materialUBOs;
    std::vector<unsigned int> m_glBuffers;
    std::vector<unsigned int> m_glVAOs;
    std::vector<Mesh> m_meshes;
    std::vector<bool> m_meshUploaded;
    std::unordered_map<int, Texture *> m_imageTextureCache;
    std::vector<std::unique_ptr<Texture>> m_textures;
    Texture *m_defaultTexture;
};

} // namespace mly
