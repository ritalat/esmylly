#include "gui.hh"

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

namespace mly {

Widget::Widget():
    m_parent(nullptr),
    m_gui(nullptr),
    m_placement(Placement::Position),
    m_fixedSize(false),
    m_visible(true),
    m_enabled(true)
{
}

Widget::~Widget()
{
    // Destroy children while this widget is still fully alive
    m_children.clear();
}

void Widget::adopt(std::unique_ptr<Widget> child)
{
    child->m_parent = this;
    m_children.push_back(std::move(child));
    markLayoutDirty();
}

void Widget::remove(Widget *child)
{
    auto it = std::find_if(m_children.begin(), m_children.end(),
                           [child](const std::unique_ptr<Widget> &c) { return c.get() == child; });
    if (it == m_children.end())
        return;

    std::unique_ptr<Widget> owned = std::move(*it);
    m_children.erase(it);

    Gui *g = gui();
    owned->m_parent = nullptr;

    if (g) {
        g->forgetTree(owned.get());
        g->m_layoutDirty = true;
        if (g->m_dispatching) {
            g->m_janitor.push_back(std::move(owned));
            return;
        }
    }
}

void Widget::clear()
{
    while (!m_children.empty())
        remove(m_children.back().get());
}

Widget *Widget::parent() const
{
    return m_parent;
}

const std::vector<std::unique_ptr<Widget>> &Widget::children() const
{
    return m_children;
}

Gui *Widget::gui() const
{
    const Widget *w = this;
    while (w->m_parent)
        w = w->m_parent;
    return w->m_gui;
}

void Widget::setGeometry(Rect r)
{
    m_geometry = r;
    m_fixedSize = true;
    markLayoutDirty();
}

void Widget::setPosition(int x, int y)
{
    m_geometry.x = x;
    m_geometry.y = y;
    markLayoutDirty();
}

void Widget::setSize(int w, int h)
{
    m_geometry.w = w;
    m_geometry.h = h;
    m_fixedSize = true;
    markLayoutDirty();
}

Rect Widget::geometry() const
{
    return m_geometry;
}

void Widget::setPlacement(Placement placement)
{
    m_placement = placement;
    markLayoutDirty();
}

Placement Widget::placement() const
{
    return m_placement;
}

Rect Widget::screenRect() const
{
    Rect r = m_geometry;
    for (const Widget *p = m_parent; p; p = p->m_parent) {
        r.x += p->m_geometry.x;
        r.y += p->m_geometry.y;
    }
    return r;
}

void Widget::setVisible(bool visible)
{
    if (visible != m_visible) {
        m_visible = visible;
        if (Gui *g = gui(); g && !visible)
            g->forgetTree(this);
        markLayoutDirty();
    }
}

bool Widget::visible() const
{
    return m_visible;
}

bool Widget::shown() const
{
    for (const Widget *w = this; w; w = w->m_parent) {
        if (!w->m_visible)
            return false;
    }
    return true;
}

void Widget::setEnabled(bool enabled)
{
    m_enabled = enabled;
}

bool Widget::enabled() const
{
    for (const Widget *w = this; w; w = w->m_parent) {
        if (!w->m_enabled)
            return false;
    }
    return true;
}

bool Widget::hovered() const
{
    Gui *g = gui();
    return g && g->m_hovered == this;
}

bool Widget::pressed() const
{
    Gui *g = gui();
    return g && g->m_pressed == this;
}

bool Widget::focused() const
{
    Gui *g = gui();
    return g && g->m_focused == this;
}

Size Widget::sizeHint() const
{
    // Bounding box of the visible children
    Size s = { 0, 0 };
    for (const auto &c : m_children) {
        if (!c->m_visible)
            continue;
        Size cs = c->m_fixedSize ? Size{ c->m_geometry.w, c->m_geometry.h } : c->sizeHint();
        s.width = std::max(s.width, c->m_geometry.x + cs.width);
        s.height = std::max(s.height, c->m_geometry.y + cs.height);
    }
    return s;
}

void Widget::layout()
{
    for (const auto &c : m_children) {
        if (!c->m_visible)
            continue;

        Size s = c->m_fixedSize ? Size{ c->m_geometry.w, c->m_geometry.h } : c->sizeHint();
        switch (c->m_placement) {
            case Placement::Position:
                c->m_geometry.w = s.width;
                c->m_geometry.h = s.height;
                break;
            case Placement::Center:
                c->m_geometry = { (m_geometry.w - s.width) / 2, (m_geometry.h - s.height) / 2, s.width, s.height };
                break;
            case Placement::Fill:
                c->m_geometry = { 0, 0, m_geometry.w, m_geometry.h };
                break;
        }
        c->layout();
    }
}

void Widget::draw(GuiPainter &painter)
{
    drawChildren(painter);
}

void Widget::drawChildren(GuiPainter &painter)
{
    // Skip children that are entirely clipped away, e.g. scrolled out of a ScrollArea
    Rect clip = painter.clipRect();
    for (const auto &c : m_children) {
        if (c->m_visible && c->screenRect().intersects(clip))
            c->draw(painter);
    }
}

void Widget::markLayoutDirty()
{
    if (Gui *g = gui())
        g->m_layoutDirty = true;
}

Widget *Widget::childAt(int x, int y)
{
    if (!m_visible || !Rect{ 0, 0, m_geometry.w, m_geometry.h }.contains(x, y))
        return nullptr;

    for (auto it = m_children.rbegin(); it != m_children.rend(); ++it) {
        Widget *c = it->get();
        if (Widget *hit = c->childAt(x - c->m_geometry.x, y - c->m_geometry.y))
            return hit;
    }
    return this;
}

bool Widget::mousePress(const MouseEvent &)
{
    return false;
}

bool Widget::mouseRelease(const MouseEvent &)
{
    return false;
}

bool Widget::mouseMove(const MouseEvent &)
{
    return false;
}

bool Widget::mouseWheel(const WheelEvent &)
{
    return false;
}

bool Widget::keyPress(const KeyEvent &)
{
    return false;
}

void Widget::hoverChanged(bool)
{
}

bool Widget::focusable() const
{
    return false;
}

const GuiStyle &Widget::style() const
{
    static const GuiStyle defaultStyle;
    Gui *g = gui();
    return g ? g->style : defaultStyle;
}

void Widget::place(Widget *child, Rect r)
{
    child->m_geometry = r;
}

} // namespace mly
