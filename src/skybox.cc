#include "skybox.hh"

#include "model.hh"
#include "shapes.hh"

#include "glad/gles2.h"

#include <algorithm>
#include <array>
#include <string_view>

namespace mly {

// World directions of the right, down and forward axes of each cubemap face's image, in the order of GL's faces
const glm::mat3 cubemapFaceAxes[6] = {
    { {  0.0f,  0.0f,  1.0f }, { 0.0f, -1.0f,  0.0f }, {  1.0f,  0.0f,  0.0f } }, // Right
    { {  0.0f,  0.0f, -1.0f }, { 0.0f, -1.0f,  0.0f }, { -1.0f,  0.0f,  0.0f } }, // Left
    { {  1.0f,  0.0f,  0.0f }, { 0.0f,  0.0f, -1.0f }, {  0.0f,  1.0f,  0.0f } }, // Top
    { {  1.0f,  0.0f,  0.0f }, { 0.0f,  0.0f,  1.0f }, {  0.0f, -1.0f,  0.0f } }, // Bottom
    { {  1.0f,  0.0f,  0.0f }, { 0.0f, -1.0f,  0.0f }, {  0.0f,  0.0f, -1.0f } }, // Front
    { { -1.0f,  0.0f,  0.0f }, { 0.0f, -1.0f,  0.0f }, {  0.0f,  0.0f,  1.0f } }, // Back
};

// Cubemap faces have the fewest texels per degree in the middle. At a quarter of the image's width, the usual choice,
// that's fewer than the image itself has, and the sky looks softer; half the width keeps the detail
static int cubemapSizeFor(const Texture &equirect)
{
    int maxSize;
    glGetIntegerv(GL_MAX_CUBE_MAP_TEXTURE_SIZE, &maxSize);
    return std::clamp(equirect.width() / 2, 1, maxSize);
}

Skybox::Skybox(std::string_view equirectImage, float exposure):
    Skybox(Texture(equirectImage), exposure)
{
}

Skybox::Skybox(Texture &&equirect, float exposure):
    m_cubemap(cubemapSizeFor(equirect)),
    m_shader("skybox.vert", "skybox.frag"),
    m_vao(0),
    m_vbo(0)
{
    init();
    renderFaces(equirect, exposure);
}

Skybox::Skybox(const std::array<std::string_view, 6> &cubemapImages):
    m_cubemap(cubemapImages),
    m_shader("skybox.vert", "skybox.frag"),
    m_vao(0),
    m_vbo(0)
{
    init();
}

Skybox::~Skybox()
{
    glDeleteVertexArrays(1, &m_vao);
    glDeleteBuffers(1, &m_vbo);
}

void Skybox::init()
{
    m_shader.use();
    m_shader.setInt("skybox", 0);

    // A cube wound to be seen from the inside, so it survives back face culling
    glGenVertexArrays(1, &m_vao);
    glBindVertexArray(m_vao);
    m_vbo = createGLBuffer(GL_ARRAY_BUFFER, skyboxVertices, sizeof(skyboxVertices));
    setVertexAttrib(0, 3, GL_FLOAT, false, static_cast<int>(3 * sizeof(float)), 0);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void Skybox::renderFaces(Texture &equirect, float exposure)
{
    Shader shader("skybox_equirect.vert", "skybox_equirect.frag");
    shader.use();
    shader.setInt("equirect", 0);
    shader.setFloat("exposure", exposure);

    // Longitude wraps around, latitude doesn't: clamping keeps the poles from blending with the opposite edge
    equirect.wrapping(GL_REPEAT, GL_CLAMP_TO_EDGE);
    equirect.activate(0);

    int savedFramebuffer;
    int savedViewport[4];
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &savedFramebuffer);
    glGetIntegerv(GL_VIEWPORT, savedViewport);

    // Tone mapping here, rather than when sampling the sky, lets the faces be 8-bit. That makes them just like those
    // of a cubemap loaded from images, and always renderable, which float formats aren't in core ES 3.0
    unsigned int framebuffer;
    glGenFramebuffers(1, &framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glViewport(0, 0, m_cubemap.size(), m_cubemap.size());

    // The vertices come from skybox_equirect.vert, not from the cube's buffer
    glBindVertexArray(m_vao);
    for (int i = 0; i < 6; ++i) {
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                               static_cast<GLenum>(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i), m_cubemap.id(), 0);
        shader.setMat3("faceAxes", cubemapFaceAxes[i]);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }
    glBindVertexArray(0);

    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(savedFramebuffer));
    glDeleteFramebuffers(1, &framebuffer);
    glViewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);
}

void Skybox::draw(const glm::mat4 &view, const glm::mat4 &projection)
{
    // skybox.vert puts the sky at depth 1, which the default GL_LESS would reject against a cleared depth buffer
    int depthFunc;
    glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
    glDepthFunc(GL_LEQUAL);

    m_shader.use();
    m_shader.setMat4("view", glm::mat4(glm::mat3(view)));
    m_shader.setMat4("projection", projection);
    m_cubemap.activate(0);

    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<int>(sizeof(skyboxVertices) / (3 * sizeof(float))));
    glBindVertexArray(0);

    glDepthFunc(static_cast<GLenum>(depthFunc));
}

void Skybox::activate(int unit)
{
    m_cubemap.activate(unit);
}

const Cubemap &Skybox::cubemap() const
{
    return m_cubemap;
}

} // namespace mly
