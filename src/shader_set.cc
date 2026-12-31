#include "shader_set.hh"

#include "glad/gles2.h"

#include <bit>
#include <cstdio>
#include <stdexcept>
#include <string>

namespace mly {

std::string shaderCapStr(ShaderCaps caps)
{
    std::string capStr;
    if (caps & CAP_A_POSITION) {
        if (!capStr.empty()) capStr += '|';
        capStr += "A_POSITION";
    }
    if (caps & CAP_A_NORMAL) {
        if (!capStr.empty()) capStr += '|';
        capStr += "A_NORMAL";
    }
    if (caps & CAP_A_TEXCOORD) {
        if (!capStr.empty()) capStr += '|';
        capStr += "A_TEXCOORD";
    }
    if (caps & CAP_A_TANGENT) {
        if (!capStr.empty()) capStr += '|';
        capStr += "A_TANGENT";
    }
    if (caps & CAP_T_COLOR) {
        if (!capStr.empty()) capStr += '|';
        capStr += "T_COLOR";
    }
    if (caps & CAP_T_NORMAL) {
        if (!capStr.empty()) capStr += '|';
        capStr += "T_NORMAL";
    }
    return capStr;
}

namespace {

struct Attribute
{
    std::string_view name;
    ShaderCaps cap;
};

const Attribute attributes[] = {
    { "inPosition", CAP_A_POSITION },
    { "inNormal", CAP_A_NORMAL },
    { "inTexCoord", CAP_A_TEXCOORD },
    { "inTangent", CAP_A_TANGENT },
};

struct Sampler
{
    const char *name;
    int unit;
    ShaderCaps cap; // 0 for textures that don't come from the primitive
};

const Sampler samplers[] = {
    { "color_0", 0, CAP_T_COLOR },
    { "normal_1", 1, CAP_T_NORMAL },
    { "cube_2", 2, 0 },
};

struct UniformBlock
{
    const char *name;
    int binding;
};

const UniformBlock uniformBlocks[] = {
    { "Camera_0", 0 },
    { "Scene_1", 1 },
    { "Model_2", 2 },
    { "Material_3", 3 },
    { "Environment_4", 4 },
};

ShaderCaps attributeCaps(unsigned int program)
{
    ShaderCaps caps = 0;
    int count = 0;
    glGetProgramiv(program, GL_ACTIVE_ATTRIBUTES, &count);
    for (int i = 0; i < count; ++i) {
        char buffer[64];
        int length = 0, size = 0;
        GLenum type = 0;
        glGetActiveAttrib(program, static_cast<GLuint>(i), sizeof(buffer), &length, &size, &type, buffer);
        std::string_view name(buffer, static_cast<size_t>(length));

        // Builtins like gl_VertexID may be listed too
        if (name.substr(0, 3) == "gl_")
            continue;

        ShaderCaps cap = 0;
        for (const Attribute &attribute : attributes) {
            if (attribute.name == name)
                cap = attribute.cap;
        }
        if (!cap)
            throw std::runtime_error("Unknown vertex attribute " + std::string(name));
        caps |= cap;
    }
    return caps;
}

} // namespace

ShaderSet::ShaderSet()
{
}

ShaderSet::~ShaderSet()
{
}

void ShaderSet::add(std::string_view vert, std::string_view frag)
{
    auto shader = std::make_unique<Shader>(vert, frag);

    ShaderCaps required = 0;
    try {
        required = attributeCaps(shader->id());
    } catch (const std::runtime_error &e) {
        throw std::runtime_error(std::string(vert) + ", " + std::string(frag) + ": " + e.what());
    }

    shader->use();
    for (const Sampler &sampler : samplers) {
        if (glGetUniformLocation(shader->id(), sampler.name) >= 0) {
            shader->setInt(sampler.name, sampler.unit);
            required |= sampler.cap;
        }
    }
    for (const UniformBlock &block : uniformBlocks) {
        if (glGetUniformBlockIndex(shader->id(), block.name) != GL_INVALID_INDEX)
            shader->bindUniformBlock(block.name, block.binding);
    }

    m_variants.push_back({ std::move(shader), required });
    m_selected.clear();
}

Shader *ShaderSet::select(ShaderCaps caps)
{
    auto cached = m_selected.find(caps);
    if (cached != m_selected.end())
        return cached->second;

    const Variant *best = nullptr;
    for (const Variant &variant : m_variants) {
        if ((variant.required & caps) == variant.required &&
            (!best || std::popcount(variant.required) > std::popcount(best->required)))
            best = &variant;
    }

    Shader *shader = best ? best->shader.get() : nullptr;
    m_selected[caps] = shader;
    return shader;
}

} // namespace mly
