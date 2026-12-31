#include "texture.hh"

#include "path.hh"

#include "glad/gles2.h"
#include "stb_image.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace mly {

GLenum channelsToFormat(int n)
{
    if (n == 1) {
        return GL_RED;
    } else if (n == 3) {
        return GL_RGB;
    } else {
        return GL_RGBA;
    }
}

// stb's flipping is global state
struct FlipOnLoad
{
    explicit FlipOnLoad(bool flip) { stbi_set_flip_vertically_on_load(flip); }
    ~FlipOnLoad() { stbi_set_flip_vertically_on_load(false); }
    FlipOnLoad(const FlipOnLoad &) = delete;
    FlipOnLoad &operator=(const FlipOnLoad &) = delete;
};

Texture::Texture(std::string_view file, bool flip):
    m_id(0),
    m_width(0),
    m_height(0)
{
    FlipOnLoad flipOnLoad(flip);

    int nrChannels;
    Path texturePath = getAssetPath(file);

    if (stbi_is_hdr(cpath(texturePath))) {
        float *data = stbi_loadf(cpath(texturePath), &m_width, &m_height, &nrChannels, 3);

        if (!data)
            throw std::runtime_error("Failed to load texture: " + texturePath.string());

        // Half floats top out at 65504: brighter texels, like an unclipped sun in an HDRI, would become Inf
        // and then NaN in tone mapping
        size_t count = static_cast<size_t>(m_width) * static_cast<size_t>(m_height) * 3;
        for (size_t i = 0; i < count; ++i)
            data[i] = std::min(data[i], 65504.0f);

        // No mipmaps: glGenerateMipmap needs a color-renderable format, which RGB16F isn't in core ES 3.0
        m_id = genTexture(false);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB16F, m_width, m_height, 0, GL_RGB, GL_FLOAT, data);
        stbi_image_free(data);
        return;
    }

    unsigned char *data = stbi_load(cpath(texturePath), &m_width, &m_height, &nrChannels, 0);

    if (!data)
        throw std::runtime_error("Failed to load texture: " + texturePath.string());

    m_id = genTexture(true);
    GLenum format = channelsToFormat(nrChannels);
    glTexImage2D(GL_TEXTURE_2D, 0, format == GL_RED ? GL_R8 : format, m_width, m_height, 0, format, GL_UNSIGNED_BYTE, data);
    glGenerateMipmap(GL_TEXTURE_2D);
    stbi_image_free(data);
}

Texture::Texture(int width, int height, int channels, const unsigned char *data):
    m_id(genTexture(true)),
    m_width(width),
    m_height(height)
{
    GLenum format = channelsToFormat(channels);
    glTexImage2D(GL_TEXTURE_2D, 0, format == GL_RED ? GL_R8 : format, width, height, 0, format, GL_UNSIGNED_BYTE, data);
    glGenerateMipmap(GL_TEXTURE_2D);
}

Texture::~Texture()
{
    if (m_id)
        glDeleteTextures(1, &m_id);
}

unsigned int Texture::genTexture(bool mipmaps)
{
    unsigned int id;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mipmaps ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    return id;
}

void Texture::activate(int unit)
{
    if (unit < 48) {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, m_id);
    }
}

unsigned int Texture::id() const
{
    return m_id;
}

int Texture::width() const
{
    return m_width;
}

int Texture::height() const
{
    return m_height;
}

void Texture::filtering(int mag, int min)
{
    glBindTexture(GL_TEXTURE_2D, m_id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, mag);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, min);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void Texture::wrapping(int s, int t)
{
    glBindTexture(GL_TEXTURE_2D, m_id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, s);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, t);
    glBindTexture(GL_TEXTURE_2D, 0);
}

// Generates and binds a cubemap with edge clamping and linear filtering
static unsigned int genCubemap()
{
    unsigned int id;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_CUBE_MAP, id);

    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    return id;
}

// Cubemap face order:
// 1. Right  (POSITIVE_X)
// 2. Left   (NEGATIVE_X)
// 3. Top    (POSITIVE_Y)
// 4. Bottom (NEGATIVE_Y)
// 5. Front  (POSITIVE_Z)
// 6. Back   (NEGATIVE_Z)
// Cubemaps are left-handed, so shaders negate z when sampling: the front face then faces -Z in the world
Cubemap::Cubemap(const std::array<std::string_view, 6> &files):
    m_id(genCubemap()),
    m_size(0)
{
    for (size_t i = 0; i < files.size(); ++i) {
        int width, height, nrChannels;
        Path texturePath = getAssetPath(files[i]);

        // Always as RGBA, whatever the file has: its rows also meet GL's default 4 byte alignment at any width
        unsigned char *data = stbi_load(cpath(texturePath), &width, &height, &nrChannels, 4);

        if (!data)
            throw std::runtime_error("Failed to load texture: " + texturePath.string());

        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + static_cast<int>(i), 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
        stbi_image_free(data);
        m_size = width;
    }
}

Cubemap::Cubemap(int size):
    m_id(genCubemap()),
    m_size(size)
{
    for (int i = 0; i < 6; ++i)
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGBA8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
}

Cubemap::~Cubemap()
{
    if (m_id)
        glDeleteTextures(1, &m_id);
}

void Cubemap::activate(int unit)
{
    if (unit < 48) {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_CUBE_MAP, m_id);
    }
}

unsigned int Cubemap::id() const
{
    return m_id;
}

int Cubemap::size() const
{
    return m_size;
}

std::vector<unsigned char> Cubemap::readFace(int face) const
{
    int savedFramebuffer;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &savedFramebuffer);

    // ES has no glGetTexImage: textures are read through a framebuffer
    unsigned int framebuffer;
    glGenFramebuffers(1, &framebuffer);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                           static_cast<GLenum>(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face), m_id, 0);

    std::vector<unsigned char> pixels(static_cast<size_t>(m_size) * static_cast<size_t>(m_size) * 4);
    glReadPixels(0, 0, m_size, m_size, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(savedFramebuffer));
    glDeleteFramebuffers(1, &framebuffer);
    return pixels;
}

void Cubemap::filtering(int mag, int min)
{
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_id);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, mag);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, min);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
}

void Cubemap::wrapping(int s, int t, int r)
{
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_id);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, s);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, t);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, r);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
}

} // namespace mly
