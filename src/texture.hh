#pragma once

#include "api_decl.hh"

#include "glad/gles2.h"

#include <array>
#include <string_view>

class MYLLY_API Texture
{
public:
    Texture(std::string_view file, bool flip = true);
    Texture(int width, int height, int channels, const unsigned char *data);
    ~Texture();
    Texture(const Texture &) = delete;
    Texture &operator=(const Texture &) = delete;
    void activate(int unit);
    unsigned int id() const;
    void filtering(int mag = GL_LINEAR, int min = GL_LINEAR_MIPMAP_LINEAR);
    void wrapping(int s = GL_REPEAT, int t = GL_REPEAT);

private:
    void genTexture(int width, int height, int channels, const unsigned char *data);
    unsigned int m_id;
};

class MYLLY_API Cubemap
{
public:
    Cubemap(const std::array<std::string_view, 6> &files);
    ~Cubemap();
    Cubemap(const Cubemap &) = delete;
    Cubemap &operator=(const Cubemap &) = delete;
    void activate(int unit);
    unsigned int id() const;
    void filtering(int mag = GL_LINEAR, int min = GL_LINEAR);
    void wrapping(int s = GL_CLAMP_TO_EDGE, int t = GL_CLAMP_TO_EDGE, int r = GL_CLAMP_TO_EDGE);

private:
    unsigned int m_id;
};
