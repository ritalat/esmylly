#pragma once

#include "api_decl.hh"

#include "glad/gles2.h"

#include <array>
#include <string_view>
#include <vector>

namespace mly {

class MYLLY_API Texture
{
public:
    // Radiance .hdr images load as linear GL_RGB16F texels (clamped to the half-float range) without mipmaps,
    // so they're minified with GL_LINEAR; other images load as 8-bit with mipmaps
    Texture(std::string_view file, bool flip = true);
    Texture(int width, int height, int channels, const unsigned char *data);
    ~Texture();
    Texture(const Texture &) = delete;
    Texture &operator=(const Texture &) = delete;
    void activate(int unit);
    unsigned int id() const;
    int width() const;
    int height() const;
    // Don't ask a texture loaded from an .hdr for a mipmapped min filter: it has no mipmaps
    void filtering(int mag = GL_LINEAR, int min = GL_LINEAR_MIPMAP_LINEAR);
    void wrapping(int s = GL_REPEAT, int t = GL_REPEAT);

private:
    unsigned int genTexture(bool mipmaps);

    unsigned int m_id;
    int m_width;
    int m_height;
};

class MYLLY_API Cubemap
{
public:
    Cubemap(const std::array<std::string_view, 6> &files);
    // 8-bit RGBA faces with undefined contents, to be rendered to
    explicit Cubemap(int size);
    ~Cubemap();
    Cubemap(const Cubemap &) = delete;
    Cubemap &operator=(const Cubemap &) = delete;
    void activate(int unit);
    unsigned int id() const;
    // Width and height of each face
    int size() const;
    // Reads back a face, in the order they're loaded in, as tightly packed RGBA rows from the top of its image down
    std::vector<unsigned char> readFace(int face) const;
    void filtering(int mag = GL_LINEAR, int min = GL_LINEAR);
    void wrapping(int s = GL_CLAMP_TO_EDGE, int t = GL_CLAMP_TO_EDGE, int r = GL_CLAMP_TO_EDGE);

private:
    unsigned int m_id;
    int m_size;
};

} // namespace mly
