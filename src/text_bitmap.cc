#include "text_bitmap.hh"

#include "font8x8_builtin.hh"
#include "shader.hh"
#include "texture.hh"

#include "glad/gles2.h"
#include "glm/glm.hpp"
#include "glm/gtc/matrix_transform.hpp"

#include <cstdint>
#include <cstring>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#define FONT_SIZEF static_cast<float>(FONT_SIZE)
#define ATLAS_SIZEF static_cast<float>(ATLAS_SIZE)
#define ATLAS_PIXELS (ATLAS_SIZE * FONT_SIZE)
#define MAX_STRING_LENGTH 1000
#define QUAD_SIZE (4 * 6)
#define MISSING_GLYPH_CELL 0x7F

// UTF8_getch function taken from SDL2's SDL_test_font.c

#define UNKNOWN_UNICODE 0xFFFD
#define UTF8_IsTrailingByte(c) ((c) >= 0x80 && (c) <= 0xBF)

namespace mly {

static uint32_t UTF8_getch(const char *src, size_t srclen, int *inc)
{
    const uint8_t *p = (const uint8_t *)src;
    size_t left = 0;
    size_t save_srclen = srclen;
    bool overlong = false;
    bool underflow = false;
    uint32_t ch = UNKNOWN_UNICODE;

    if (srclen == 0) {
        return UNKNOWN_UNICODE;
    }
    if (p[0] >= 0xFC) {
        if ((p[0] & 0xFE) == 0xFC) {
            if (p[0] == 0xFC && (p[1] & 0xFC) == 0x80) {
                overlong = true;
            }
            ch = (uint32_t)(p[0] & 0x01);
            left = 5;
        }
    } else if (p[0] >= 0xF8) {
        if ((p[0] & 0xFC) == 0xF8) {
            if (p[0] == 0xF8 && (p[1] & 0xF8) == 0x80) {
                overlong = true;
            }
            ch = (uint32_t)(p[0] & 0x03);
            left = 4;
        }
    } else if (p[0] >= 0xF0) {
        if ((p[0] & 0xF8) == 0xF0) {
            if (p[0] == 0xF0 && (p[1] & 0xF0) == 0x80) {
                overlong = true;
            }
            ch = (uint32_t)(p[0] & 0x07);
            left = 3;
        }
    } else if (p[0] >= 0xE0) {
        if ((p[0] & 0xF0) == 0xE0) {
            if (p[0] == 0xE0 && (p[1] & 0xE0) == 0x80) {
                overlong = true;
            }
            ch = (uint32_t)(p[0] & 0x0F);
            left = 2;
        }
    } else if (p[0] >= 0xC0) {
        if ((p[0] & 0xE0) == 0xC0) {
            if ((p[0] & 0xDE) == 0xC0) {
                overlong = true;
            }
            ch = (uint32_t)(p[0] & 0x1F);
            left = 1;
        }
    } else {
        if (!(p[0] & 0x80)) {
            ch = (uint32_t)p[0];
        }
    }
    --srclen;
    while (left > 0 && srclen > 0) {
        ++p;
        if ((p[0] & 0xC0) != 0x80) {
            ch = UNKNOWN_UNICODE;
            break;
        }
        ch <<= 6;
        ch |= (p[0] & 0x3F);
        --srclen;
        --left;
    }
    if (left > 0) {
        underflow = true;
    }

    if (overlong || underflow ||
        (ch >= 0xD800 && ch <= 0xDFFF) ||
        (ch == 0xFFFE || ch == 0xFFFF) || ch > 0x10FFFF) {
        ch = UNKNOWN_UNICODE;
    }

    *inc = (int)(save_srclen - srclen);

    return ch;
}

// Walks a UTF-8 string and calls glyph(x, y, cell) for each glyph to draw, with (x, y) the glyph's
// unscaled top-left corner relative to the string's origin. Returns the string's unscaled extent.
template<typename GlyphFn>
static Size layoutGlyphs(std::string_view str, GlyphFn &&glyph)
{
    const char *s = str.data();
    size_t len = str.length();
    int curx = 0;
    int cury = 0;
    int maxx = 0;

    while (len > 0) {
        int advance = 0;
        uint32_t ch = UTF8_getch(s, len, &advance);

        if (ch == 0x0A) {
            // Newline
            curx = 0;
            cury += FONT_SIZE;
        } else if (ch == 0x09) {
            // Tab
            curx += FONT_SIZE * 4;
        } else if (ch == 0x20) {
            // Space
            curx += FONT_SIZE;
        } else {
            glyph(curx, cury, ch <= 0xFF ? ch : MISSING_GLYPH_CELL);
            curx += FONT_SIZE;
        }

        if (curx > maxx)
            maxx = curx;

        s += advance;
        len -= static_cast<size_t>(advance);
    }

    if (str.empty())
        return { 0, 0 };
    return { maxx, cury + FONT_SIZE };
}

// Appends two triangles per glyph as (x, y, u, v) vertices, u/v in atlas cell units
static Size appendGlyphQuads(std::string_view str, std::vector<float> &verts)
{
    return layoutGlyphs(str, [&verts](int gx, int gy, uint32_t cell) {
        float x0 = static_cast<float>(gx);
        float y0 = static_cast<float>(gy);
        float x1 = x0 + FONT_SIZEF;
        float y1 = y0 + FONT_SIZEF;
        float u0 = static_cast<float>(cell % ATLAS_SIZE);
        float v0 = static_cast<float>(cell / ATLAS_SIZE);
        float u1 = u0 + 1.0f;
        float v1 = v0 + 1.0f;

        const float quad[QUAD_SIZE] = {
            x0, y0, u0, v0,
            x0, y1, u0, v1,
            x1, y1, u1, v1,
            x0, y0, u0, v0,
            x1, y1, u1, v1,
            x1, y0, u1, v0
        };
        verts.insert(verts.end(), std::begin(quad), std::end(quad));
    });
}

// Sets up the (position, texcoord) attributes for the currently bound VAO and array buffer
static void setupGlyphAttribs()
{
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(1);
}

// 16x16 grid of 8x8 cells indexed by codepoint, one byte per pixel, rows top to bottom
static std::vector<unsigned char> buildBuiltinAtlas()
{
    std::vector<unsigned char> pixels(ATLAS_PIXELS * ATLAS_PIXELS, 0);

    auto putGlyph = [&pixels](int glyph, int cell) {
        const unsigned char *rows = &font8x8BuiltinData[glyph * FONT_SIZE];
        int cellx = (cell % ATLAS_SIZE) * FONT_SIZE;
        int celly = (cell / ATLAS_SIZE) * FONT_SIZE;
        for (int iy = 0; iy < FONT_SIZE; ++iy) {
            for (int ix = 0; ix < FONT_SIZE; ++ix) {
                if (rows[iy] & (1 << ix))
                    pixels[static_cast<size_t>((celly + iy) * ATLAS_PIXELS + cellx + ix)] = 0xFF;
            }
        }
    };

    for (int glyph = 0; glyph < FONT8X8_BUILTIN_MISSING_GLYPH; ++glyph)
        putGlyph(glyph, glyph < 94 ? glyph + 33 : glyph - 94 + 161);
    putGlyph(FONT8X8_BUILTIN_MISSING_GLYPH, MISSING_GLYPH_CELL);

    return pixels;
}

namespace {

// Text is drawn as a 2D overlay: blended, without depth testing, and without culling since the y-down
// projection flips triangle winding. The previous state is restored afterwards.
struct TextGLState
{
    TextGLState():
        blend(glIsEnabled(GL_BLEND)),
        depthTest(glIsEnabled(GL_DEPTH_TEST)),
        cullFace(glIsEnabled(GL_CULL_FACE))
    {
        glEnable(GL_BLEND);
        // "Over" for alpha too, so text keeps an opaque framebuffer opaque (matters for the WebGL canvas)
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
    }

    ~TextGLState()
    {
        glBindVertexArray(0);
        glBindTexture(GL_TEXTURE_2D, 0);
        restore(GL_BLEND, blend);
        restore(GL_DEPTH_TEST, depthTest);
        restore(GL_CULL_FACE, cullFace);
    }

    static void restore(GLenum cap, GLboolean enabled)
    {
        if (enabled)
            glEnable(cap);
        else
            glDisable(cap);
    }

    GLboolean blend;
    GLboolean depthTest;
    GLboolean cullFace;
};

} // namespace

TextBuffer::TextBuffer():
    m_vao(0),
    m_vbo(0),
    m_vertexCount(0),
    m_size({ 0, 0 })
{
}

TextBuffer::TextBuffer(std::string_view str):
    TextBuffer()
{
    setString(str);
}

TextBuffer::~TextBuffer()
{
    release();
}

TextBuffer::TextBuffer(TextBuffer &&other) noexcept:
    m_vao(std::exchange(other.m_vao, 0)),
    m_vbo(std::exchange(other.m_vbo, 0)),
    m_vertexCount(std::exchange(other.m_vertexCount, 0)),
    m_string(std::move(other.m_string)),
    m_size(std::exchange(other.m_size, { 0, 0 }))
{
    other.m_string.clear();
}

TextBuffer &TextBuffer::operator=(TextBuffer &&other) noexcept
{
    if (this != &other) {
        release();
        m_vao = std::exchange(other.m_vao, 0);
        m_vbo = std::exchange(other.m_vbo, 0);
        m_vertexCount = std::exchange(other.m_vertexCount, 0);
        m_string = std::move(other.m_string);
        other.m_string.clear();
        m_size = std::exchange(other.m_size, { 0, 0 });
    }
    return *this;
}

void TextBuffer::release()
{
    if (m_vao)
        glDeleteVertexArrays(1, &m_vao);
    if (m_vbo)
        glDeleteBuffers(1, &m_vbo);
    m_vao = 0;
    m_vbo = 0;
    m_vertexCount = 0;
}

void TextBuffer::setString(std::string_view str)
{
    if (str == m_string)
        return;

    m_string = str;

    std::vector<float> verts;
    verts.reserve(QUAD_SIZE * m_string.size());
    m_size = appendGlyphQuads(m_string, verts);
    m_vertexCount = static_cast<int>(verts.size() / 4);

    if (!m_vao) {
        glGenVertexArrays(1, &m_vao);
        glGenBuffers(1, &m_vbo);
        glBindVertexArray(m_vao);
        glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
        setupGlyphAttribs();
        glBindVertexArray(0);
    } else {
        glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    }

    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(sizeof(float) * verts.size()),
                 verts.empty() ? nullptr : verts.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

const std::string &TextBuffer::string() const
{
    return m_string;
}

Size TextBuffer::size() const
{
    return m_size;
}

TextRendererLatin1::TextRendererLatin1(int w, int h):
    m_textShader("text_bitmap.vert", "text_bitmap.frag"),
    m_textVAO(0),
    m_textVBO(0),
    m_color(1.0f, 1.0f, 1.0f),
    m_scale(1.0f),
    m_texScale({ 1.0f / ATLAS_SIZEF, 0.0f, 0.0f, 1.0f / ATLAS_SIZEF })
{
    std::vector<unsigned char> atlas = buildBuiltinAtlas();
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    m_fontTexture = std::make_unique<Texture>(ATLAS_PIXELS, ATLAS_PIXELS, 1, atlas.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    setWindowSize(w, h);
    init();
}

TextRendererLatin1::TextRendererLatin1(int w, int h, std::string_view fontName):
    m_textShader("text_bitmap.vert", "text_bitmap.frag"),
    m_textVAO(0),
    m_textVBO(0),
    m_color(1.0f, 1.0f, 1.0f),
    m_scale(1.0f),
    m_texScale({ 1.0f / ATLAS_SIZEF, 0.0f, 0.0f, 1.0f / ATLAS_SIZEF })
{
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    m_fontTexture = std::make_unique<Texture>(fontName, false);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    setWindowSize(w, h);
    init();
}

void TextRendererLatin1::init()
{
    m_fontTexture->filtering(GL_NEAREST, GL_NEAREST);
    m_fontTexture->wrapping(GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);

    glGenVertexArrays(1, &m_textVAO);
    glBindVertexArray(m_textVAO);

    glGenBuffers(1, &m_textVBO);
    glBindBuffer(GL_ARRAY_BUFFER, m_textVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(float) * QUAD_SIZE * MAX_STRING_LENGTH, NULL, GL_DYNAMIC_DRAW);
    setupGlyphAttribs();

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

TextRendererLatin1::~TextRendererLatin1()
{
    if (m_textVAO)
        glDeleteVertexArrays(1, &m_textVAO);

    if (m_textVBO)
        glDeleteBuffers(1, &m_textVBO);
}

void TextRendererLatin1::setWindowSize(int w, int h)
{
    m_projection = glm::ortho(0.0f, static_cast<float>(w), static_cast<float>(h), 0.0f);
}

void TextRendererLatin1::setScale(float scale)
{
    m_scale = scale;
}

void TextRendererLatin1::setColor(glm::vec3 color)
{
    m_color = color;
}

void TextRendererLatin1::setColor(float r, float g, float b)
{
    m_color = glm::vec3(r, g, b);
}

Size TextRendererLatin1::measure(std::string_view str)
{
    return layoutGlyphs(str, [](int, int, uint32_t) {});
}

void TextRendererLatin1::useShader(int x, int y)
{
    m_fontTexture->activate(0);

    m_textShader.use();
    m_textShader.setMat4("projection", m_projection);
    m_textShader.setMat2("texScale", m_texScale);
    m_textShader.setVec2("offset", glm::vec2(static_cast<float>(x), static_cast<float>(y)));
    m_textShader.setFloat("scale", m_scale);
    m_textShader.setVec3("color", m_color);
    m_textShader.setInt("font", 0);
}

void TextRendererLatin1::drawString(int x, int y, std::string_view str)
{
    m_strVerts.clear();
    appendGlyphQuads(str, m_strVerts);
    size_t quads = m_strVerts.size() / QUAD_SIZE;
    if (quads == 0)
        return;

    TextGLState state;
    useShader(x, y);
    glBindVertexArray(m_textVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_textVBO);

    for (size_t first = 0; first < quads; first += MAX_STRING_LENGTH) {
        size_t count = quads - first < MAX_STRING_LENGTH ? quads - first : MAX_STRING_LENGTH;
        glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(sizeof(float) * QUAD_SIZE * count),
                        &m_strVerts[QUAD_SIZE * first]);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(6 * count));
    }

    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void TextRendererLatin1::draw(const TextBuffer &text, int x, int y)
{
    if (text.m_vertexCount < 1)
        return;

    TextGLState state;
    useShader(x, y);
    glBindVertexArray(text.m_vao);
    glDrawArrays(GL_TRIANGLES, 0, text.m_vertexCount);
}

} // namespace mly
