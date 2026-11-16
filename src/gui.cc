#include "gui.hh"

#include "gllelu.hh"
#include "shader.hh"
#include "text_bitmap.hh"

#include "glad/gles2.h"
#include "glm/glm.hpp"
#include "glm/gtc/matrix_transform.hpp"
#include "SDL3/SDL.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

// GuiPainter

GuiPainter::GuiPainter(int w, int h):
    m_text(w, h),
    m_rectShader("ui_rect.vert", "ui_rect.frag"),
    m_rectVAO(0),
    m_rectVBO(0),
    m_savedBlend(false),
    m_savedDepthTest(false),
    m_savedCullFace(false)
{
    const float unitQuad[] = {
        0.0f, 0.0f,
        0.0f, 1.0f,
        1.0f, 1.0f,
        0.0f, 0.0f,
        1.0f, 1.0f,
        1.0f, 0.0f
    };

    glGenVertexArrays(1, &m_rectVAO);
    glBindVertexArray(m_rectVAO);
    glGenBuffers(1, &m_rectVBO);
    glBindBuffer(GL_ARRAY_BUFFER, m_rectVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(unitQuad), unitQuad, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    setViewport(w, h);
}

GuiPainter::~GuiPainter()
{
    if (m_rectVAO)
        glDeleteVertexArrays(1, &m_rectVAO);
    if (m_rectVBO)
        glDeleteBuffers(1, &m_rectVBO);
}

void GuiPainter::setViewport(int w, int h)
{
    m_projection = glm::ortho(0.0f, static_cast<float>(w), static_cast<float>(h), 0.0f);
    m_text.setWindowSize(w, h);
}

void GuiPainter::begin()
{
    m_savedBlend = glIsEnabled(GL_BLEND);
    m_savedDepthTest = glIsEnabled(GL_DEPTH_TEST);
    m_savedCullFace = glIsEnabled(GL_CULL_FACE);

    glEnable(GL_BLEND);
    // "Over" for alpha too, so overlays keep an opaque framebuffer opaque (matters for the WebGL canvas)
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    // Uniforms persist per program, so the projection only needs uploading once per pass
    m_rectShader.use();
    m_rectShader.setMat4("projection", m_projection);
}

void GuiPainter::end()
{
    glBindVertexArray(0);
    auto restore = [](GLenum cap, bool enabled) {
        if (enabled)
            glEnable(cap);
        else
            glDisable(cap);
    };
    restore(GL_BLEND, m_savedBlend);
    restore(GL_DEPTH_TEST, m_savedDepthTest);
    restore(GL_CULL_FACE, m_savedCullFace);
}

void GuiPainter::drawRect(Rect r, const glm::vec4 &fill, const glm::vec4 &border, int borderWidth)
{
    if (r.w <= 0 || r.h <= 0)
        return;

    int t = std::max(0, std::min(borderWidth, std::min(r.w, r.h) / 2));
    if (fill.a <= 0.0f && (t == 0 || border.a <= 0.0f))
        return;

    m_rectShader.use();
    m_rectShader.setVec4("rect", static_cast<float>(r.x), static_cast<float>(r.y),
                                 static_cast<float>(r.w), static_cast<float>(r.h));
    m_rectShader.setVec4("fillColor", fill);
    m_rectShader.setVec4("borderColor", border);
    m_rectShader.setFloat("borderWidth", static_cast<float>(t));
    glBindVertexArray(m_rectVAO);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

void GuiPainter::fillRect(Rect r, const glm::vec4 &color)
{
    drawRect(r, color);
}

void GuiPainter::strokeRect(Rect r, const glm::vec4 &color, int thickness)
{
    drawRect(r, glm::vec4(0.0f), color, thickness);
}

void GuiPainter::text(const TextBuffer &text, int x, int y, const glm::vec3 &color, int scale)
{
    m_text.setColor(color);
    m_text.setScale(static_cast<float>(scale));
    m_text.draw(text, x, y);
}

// Gui

Gui::Gui(GLlelu *app):
    m_app(app),
    m_painter(app->fbSize().width, app->fbSize().height),
    m_root(std::make_unique<Widget>()),
    m_hovered(nullptr),
    m_pressed(nullptr),
    m_focused(nullptr),
    m_pressedButton(0),
    m_layoutDirty(true),
    m_dispatching(false)
{
    m_root->m_gui = this;
    updateSize();
}

Gui::~Gui()
{
    m_janitor.clear();
    m_root.reset();
}

Widget &Gui::root()
{
    return *m_root;
}

Widget *Gui::hoveredWidget() const
{
    return m_hovered;
}

Widget *Gui::pressedWidget() const
{
    return m_pressed;
}

Widget *Gui::focusWidget() const
{
    return m_focused;
}

void Gui::setFocus(Widget *widget)
{
    m_focused = widget;
}

void Gui::updateSize()
{
    Size fb = m_app->fbSize();
    m_painter.setViewport(fb.width, fb.height);
    Widget::place(m_root.get(), { 0, 0, fb.width, fb.height });
    m_layoutDirty = true;
}

void Gui::ensureLayout()
{
    if (m_layoutDirty) {
        m_layoutDirty = false;
        m_root->layout();
    }
}

void Gui::forgetTree(Widget *widget)
{
    auto inTree = [widget](const Widget *w) {
        for (; w; w = w->m_parent) {
            if (w == widget)
                return true;
        }
        return false;
    };

    if (inTree(m_hovered))
        m_hovered = nullptr;
    if (inTree(m_pressed))
        m_pressed = nullptr;
    if (inTree(m_focused))
        m_focused = nullptr;
}

void Gui::setHovered(Widget *widget)
{
    if (widget == m_hovered)
        return;

    Widget *old = m_hovered;
    m_hovered = widget;
    if (old)
        old->hoverChanged(false);
    if (widget && widget == m_hovered)
        widget->hoverChanged(true);
}

void Gui::updateHover(int x, int y, bool buttonsHeld)
{
    Widget *hit = m_root->childAt(x, y);
    if (hit == m_root.get())
        hit = nullptr;

    if (m_pressed) {
        // While a widget holds the implicit grab, only it can be hovered
        setHovered(hit == m_pressed ? m_pressed : nullptr);
    } else if (buttonsHeld) {
        // A drag that started outside the GUI (e.g. a camera drag) doesn't highlight widgets
        setHovered(nullptr);
    } else {
        setHovered(hit);
    }
}

void Gui::toFramebuffer(float wx, float wy, int &x, int &y) const
{
    Size win = m_app->windowSize();
    Size fb = m_app->fbSize();
    float sx = win.width > 0 ? static_cast<float>(fb.width) / static_cast<float>(win.width) : 1.0f;
    float sy = win.height > 0 ? static_cast<float>(fb.height) / static_cast<float>(win.height) : 1.0f;
    x = static_cast<int>(std::floor(wx * sx));
    y = static_cast<int>(std::floor(wy * sy));
}

void Gui::focusNext(bool reverse)
{
    std::vector<Widget *> order;
    std::vector<Widget *> stack = { m_root.get() };
    while (!stack.empty()) {
        Widget *w = stack.back();
        stack.pop_back();
        if (!w->m_visible)
            continue;
        if (w->focusable() && w->enabled())
            order.push_back(w);
        for (auto it = w->m_children.rbegin(); it != w->m_children.rend(); ++it)
            stack.push_back(it->get());
    }

    if (order.empty())
        return;

    auto it = std::find(order.begin(), order.end(), m_focused);
    if (it == order.end()) {
        m_focused = reverse ? order.back() : order.front();
    } else if (reverse) {
        m_focused = it == order.begin() ? order.back() : *(it - 1);
    } else {
        m_focused = it + 1 == order.end() ? order.front() : *(it + 1);
    }
}

bool Gui::event(const SDL_Event *event)
{
    struct DispatchGuard
    {
        explicit DispatchGuard(Gui *gui): g(gui) { g->m_dispatching = true; }
        ~DispatchGuard()
        {
            g->m_dispatching = false;
            g->m_janitor.clear();
        }
        Gui *g;
    } guard(this);

    switch (event->type) {
        case SDL_EVENT_WINDOW_RESIZED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            if (event->window.windowID == m_app->windowId())
                updateSize();
            return false;

        case SDL_EVENT_WINDOW_MOUSE_LEAVE:
            if (!m_pressed)
                setHovered(nullptr);
            return false;

        default:
            break;
    }

    ensureLayout();

    switch (event->type) {
        case SDL_EVENT_MOUSE_MOTION: {
            if (m_app->windowGrab()) {
                setHovered(nullptr);
                return false;
            }
            int x, y;
            toFramebuffer(event->motion.x, event->motion.y, x, y);
            updateHover(x, y, event->motion.state != 0);
            if (!m_pressed)
                return false;
            Rect r = m_pressed->screenRect();
            m_pressed->mouseMove({ x - r.x, y - r.y, 0 });
            return true;
        }

        case SDL_EVENT_MOUSE_BUTTON_DOWN: {
            if (m_app->windowGrab())
                return false;
            if (m_pressed)
                return true;
            int x, y;
            toFramebuffer(event->button.x, event->button.y, x, y);
            Widget *hit = m_root->childAt(x, y);
            if (!hit || hit == m_root.get()) {
                m_focused = nullptr;
                return false;
            }

            Widget *accepted = nullptr;
            for (Widget *w = hit; w && w != m_root.get(); w = w->m_parent) {
                Rect r = w->screenRect();
                if (w->enabled() && w->mousePress({ x - r.x, y - r.y, event->button.button })) {
                    accepted = w;
                    break;
                }
            }

            // The press handler may have removed the widget from the tree
            if (accepted && accepted->gui() != this)
                accepted = nullptr;
            m_pressed = accepted;
            m_pressedButton = event->button.button;
            m_focused = accepted && accepted->focusable() ? accepted : nullptr;
            updateHover(x, y, true);
            return true;
        }

        case SDL_EVENT_MOUSE_BUTTON_UP: {
            if (!m_pressed)
                return false;
            if (event->button.button != m_pressedButton)
                return true;
            int x, y;
            toFramebuffer(event->button.x, event->button.y, x, y);
            Widget *w = m_pressed;
            m_pressed = nullptr;
            Rect r = w->screenRect();
            w->mouseRelease({ x - r.x, y - r.y, event->button.button });
            // The release callback may have changed the tree, so hit-test against the updated layout
            ensureLayout();
            updateHover(x, y, false);
            return true;
        }

        case SDL_EVENT_MOUSE_WHEEL: {
            if (m_app->windowGrab())
                return false;
            int x, y;
            toFramebuffer(event->wheel.mouse_x, event->wheel.mouse_y, x, y);
            Widget *hit = m_root->childAt(x, y);
            return hit && hit != m_root.get();
        }

        case SDL_EVENT_KEY_DOWN: {
            if (event->key.key == SDLK_TAB) {
                bool hadFocusable = m_focused != nullptr;
                focusNext((event->key.mod & SDL_KMOD_SHIFT) != 0);
                return hadFocusable || m_focused != nullptr;
            }
            if (event->key.key == SDLK_ESCAPE)
                return false;
            if (m_focused && m_focused->shown() && m_focused->enabled())
                return m_focused->keyPress({ event->key.scancode, event->key.key, event->key.mod });
            return false;
        }

        default:
            return false;
    }
}

void Gui::draw()
{
    m_janitor.clear();
    ensureLayout();
    m_painter.begin();
    m_root->draw(m_painter);
    m_painter.end();
}
