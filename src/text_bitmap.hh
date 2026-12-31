#pragma once

#include "api_decl.hh"
#include "esmylly.hh"
#include "shader.hh"
#include "texture.hh"

#include "glm/glm.hpp"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#define FONT_NAME "font8x8.png"
#define FONT_SIZE 8
#define ATLAS_SIZE 16

namespace mly {

// Cached text object with prebuilt vertex data
class MYLLY_API TextBuffer
{
public:
    TextBuffer();
    explicit TextBuffer(std::string_view str);
    ~TextBuffer();
    TextBuffer(const TextBuffer &) = delete;
    TextBuffer &operator=(const TextBuffer &) = delete;
    TextBuffer(TextBuffer &&other) noexcept;
    TextBuffer &operator=(TextBuffer &&other) noexcept;

    // Rebuilds the vertex data only if str differs from the current string
    void setString(std::string_view str);
    const std::string &string() const;
    // Unscaled extent in pixels, same as TextRendererLatin1::measure(string())
    Size size() const;

private:
    friend class TextRendererLatin1;
    void release();

    unsigned int m_vao;
    unsigned int m_vbo;
    int m_vertexCount;
    std::string m_string;
    Size m_size;
};

class MYLLY_API TextRendererLatin1
{
public:
    // Uses the builtin font from font8x8_builtin.hh
    TextRendererLatin1(int w, int h);
    // Loads the atlas from an image file eg. font8x8.png
    TextRendererLatin1(int w, int h, std::string_view fontName);
    ~TextRendererLatin1();
    TextRendererLatin1(const TextRendererLatin1 &) = delete;
    TextRendererLatin1 &operator=(const TextRendererLatin1 &) = delete;
    void setWindowSize(int w, int h);
    void setScale(float scale);
    void setColor(glm::vec3 color);
    void setColor(float r, float g, float b);
    // Builds and uploads the string's vertices on every call
    void drawString(int x, int y, std::string_view str);
    // Draws a cached string with the current color and scale
    void draw(const TextBuffer &text, int x, int y);
    // Unscaled extent of str in pixels: widest line by number of lines, in FONT_SIZE cells
    static Size measure(std::string_view str);

private:
    void init();
    void useShader(int x, int y);

    Shader m_textShader;
    std::unique_ptr<Texture> m_fontTexture;
    unsigned int m_textVAO;
    unsigned int m_textVBO;
    glm::vec3 m_color;
    float m_scale;
    glm::mat4 m_projection;
    glm::mat2 m_texScale;
    std::vector<float> m_strVerts;
};

} // namespace mly
