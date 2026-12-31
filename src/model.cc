#include "model.hh"

#include "shader_set.hh"

#include "glad/gles2.h"

#include <cstdint>

namespace mly {

void Mesh::addPrim(Prim prim, const Bounds &primBounds)
{
    m_prims.push_back(prim);
    m_bounds.expand(primBounds);
}

const Bounds &Mesh::bounds() const
{
    return m_bounds;
}

void Mesh::draw(ShaderSet &shaders, const glm::mat4 &world, GLRenderState &state) const
{
    ModelUBO modelData {
        .model = world,
        .normalMat = glm::transpose(glm::inverse(world))
    };
    glBindBuffer(GL_UNIFORM_BUFFER, state.modelUBO);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(modelData), &modelData);

    for (const Prim &prim : m_prims) {
        Shader *shader = shaders.select(prim.caps);
        if (!shader)
            continue;
        if (state.boundShader != shader) {
            shader->use();
            state.boundShader = shader;
        }
        if (state.boundVAO != prim.vao) {
            glBindVertexArray(prim.vao);
            state.boundVAO = prim.vao;
        }
        if (state.boundMaterialUBO != prim.materialUBO) {
            glBindBufferBase(GL_UNIFORM_BUFFER, 3, prim.materialUBO);
            state.boundMaterialUBO = prim.materialUBO;
        }

        prim.colorTexture->activate(0);
        if (prim.normalTexture) {
            prim.normalTexture->activate(1);
        }
        glDrawElements(GL_TRIANGLES, static_cast<int>(prim.indexCount), prim.indexComponentType,
                       reinterpret_cast<void *>(static_cast<uintptr_t>(prim.indexByteOffset)));
    }

    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

unsigned int createGLBuffer(unsigned int target, const void *data, size_t byteLength)
{
    unsigned int buf;
    glGenBuffers(1, &buf);
    glBindBuffer(target, buf);
    glBufferData(target, static_cast<GLsizeiptr>(byteLength), data, GL_STATIC_DRAW);
    return buf;
}

void setVertexAttrib(unsigned int location, int numComponents, unsigned int glComponentType,
                     bool normalized, int strideBytes, size_t offsetBytes)
{
    glVertexAttribPointer(location, numComponents, glComponentType, normalized ? GL_TRUE : GL_FALSE,
                          strideBytes, reinterpret_cast<void *>(offsetBytes));
    glEnableVertexAttribArray(location);
}

} // namespace mly
