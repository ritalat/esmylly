#pragma once

#include "api_decl.hh"
#include "shader.hh"

#include <memory>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace mly {

// Add a shader preprocess step to deal with permutations (glslang + spirv-cross / glslang -E ?)
typedef uint32_t ShaderCaps;

typedef enum ShaderCapBits {
    // vertex attributes
    CAP_A_POSITION = 0x00000001,
    CAP_A_NORMAL = 0x00000002,
    CAP_A_TEXCOORD = 0x00000004,
    CAP_A_TANGENT = 0x00000008,
    // textures
    CAP_T_COLOR = 0x00000010,
    CAP_T_NORMAL = 0x00000020
} ShaderCapBits;

std::string shaderCapStr(ShaderCaps caps);

// Shader variants to draw a node tree with, one of them selected for each primitive by its ShaderCaps
class MYLLY_API ShaderSet
{
public:
    ShaderSet();
    ~ShaderSet();
    ShaderSet(const ShaderSet &) = delete;
    ShaderSet &operator=(const ShaderSet &) = delete;

    // Shader's required caps are automatically calculated on load
    // Also sets the standard set of texture units and uniform block bindings
    void add(std::string_view vert, std::string_view frag);
    // The shader using the most of what the primitive has without requiring anything it doesn't have
    // Or nullptr if there's none
    Shader *select(ShaderCaps caps);

private:
    struct Variant
    {
        std::unique_ptr<Shader> shader;
        ShaderCaps required;
    };

    std::vector<Variant> m_variants;
    std::unordered_map<ShaderCaps, Shader *> m_selected;
};

} // namespace mly
