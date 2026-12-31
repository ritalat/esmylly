#pragma once

#include "api_decl.hh"
#include "shader.hh"
#include "shader_set.hh"
#include "texture.hh"

#include "glm/glm.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace mly {

struct ModelUBO
{
    glm::mat4 model;
    glm::mat4 normalMat;
};

struct MaterialUBO
{
    glm::vec4 colorFactor;
    float normalScale;
    float shininess;
    float pad0;
    float pad1;
};

struct GLRenderState
{
    unsigned int boundVAO;
    unsigned int modelUBO;
    unsigned int boundMaterialUBO;
    Shader *boundShader;
};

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

    void expand(const Bounds &b)
    {
        if (b.valid) {
            expand(b.min);
            expand(b.max);
        }
    }
};

struct Prim
{
    unsigned int vao;
    unsigned int indexCount;
    unsigned int indexByteOffset;
    unsigned int indexComponentType;
    Texture *colorTexture;
    Texture *normalTexture;
    unsigned int materialUBO;
    ShaderCaps caps;
};

class MYLLY_API Mesh
{
public:
    // primBounds is the primitive's vertex positions' bounds, left invalid if unknown
    void addPrim(Prim prim, const Bounds &primBounds);
    // Of the primitives whose bounds are known
    const Bounds &bounds() const;
    void draw(ShaderSet &shaders, const glm::mat4 &world, GLRenderState &state) const;

private:
    std::vector<Prim> m_prims;
    Bounds m_bounds;
};

unsigned int createGLBuffer(unsigned int target, const void *data, size_t byteLength);
void setVertexAttrib(unsigned int location, int numComponents, unsigned int glComponentType,
                     bool normalized, int strideBytes, size_t offsetBytes);

} // namespace mly
