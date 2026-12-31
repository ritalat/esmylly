#pragma once

#include "api_decl.hh"
#include "shader.hh"
#include "texture.hh"

#include "glm/glm.hpp"

#include <array>
#include <string_view>

namespace mly {

class MYLLY_API Skybox
{
public:
    // Tonemaps and bakes HDRI into a classic cubemap on load
    explicit Skybox(std::string_view equirectImage, float exposure = 1.0f);
    // Load a normal cubemap directly
    explicit Skybox(const std::array<std::string_view, 6> &cubemapImages);
    ~Skybox();
    Skybox(const Skybox &) = delete;
    Skybox &operator=(const Skybox &) = delete;

    // Should be drawn after the scene
    void draw(const glm::mat4 &view, const glm::mat4 &projection);
    // Shaders sampling it must negate the direction's z, see skybox.frag
    void activate(int unit);
    const Cubemap &cubemap() const;

private:
    Skybox(Texture &&equirect, float exposure);
    void init();
    void renderFaces(Texture &equirect, float exposure);

    Cubemap m_cubemap;
    Shader m_shader;
    unsigned int m_vao;
    unsigned int m_vbo;
};

} // namespace mly
