#include "gui.hh"

#include "text_bitmap.hh"

#include "SDL3/SDL.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>

namespace mly {

static Size scaled(Size s, int scale)
{
    return { s.width * scale, s.height * scale };
}

static bool isActivateKey(const KeyEvent &event)
{
    return event.key == SDLK_SPACE || event.key == SDLK_RETURN || event.key == SDLK_KP_ENTER;
}

// Label

Label::Label(std::string_view text):
    m_text(text)
{
}

void Label::setText(std::string_view text)
{
    if (text != m_text.string()) {
        m_text.setString(text);
        markLayoutDirty();
    }
}

const std::string &Label::text() const
{
    return m_text.string();
}

void Label::setColor(glm::vec3 color)
{
    m_color = color;
}

Size Label::sizeHint() const
{
    return scaled(m_text.size(), style().textScale);
}

void Label::draw(GuiPainter &painter)
{
    const GuiStyle &s = style();
    Rect r = screenRect();
    Size t = scaled(m_text.size(), s.textScale);
    glm::vec3 color = enabled() ? m_color.value_or(s.text) : s.textDisabled;
    painter.text(m_text, r.x, r.y + (r.h - t.height) / 2, color, s.textScale);
}

// Button

Button::Button(std::string_view text):
    m_text(text),
    m_flat(false),
    m_alignment(Alignment::Center)
{
}

void Button::setFlat(bool flat)
{
    m_flat = flat;
}

void Button::setTextAlignment(Alignment alignment)
{
    m_alignment = alignment;
}

void Button::setText(std::string_view text)
{
    if (text != m_text.string()) {
        m_text.setString(text);
        markLayoutDirty();
    }
}

const std::string &Button::text() const
{
    return m_text.string();
}

Size Button::sizeHint() const
{
    const GuiStyle &s = style();
    Size t = scaled(m_text.size(), s.textScale);
    return { t.width + 2 * s.padding, t.height + 2 * s.padding };
}

void Button::draw(GuiPainter &painter)
{
    const GuiStyle &s = style();
    Rect r = screenRect();

    const glm::vec4 none(0.0f);
    glm::vec4 bg = m_flat ? none : s.button;
    if (!enabled())
        bg = m_flat ? none : s.buttonDisabled;
    else if (pressed() && hovered())
        bg = s.buttonPressed;
    else if (hovered() || pressed())
        bg = s.buttonHover;

    painter.drawRect(r, bg, s.focus, focused() ? s.border : 0);

    Size t = scaled(m_text.size(), s.textScale);
    int x = m_alignment == Alignment::Left ? r.x + s.padding : r.x + (r.w - t.width) / 2;
    painter.text(m_text, x, r.y + (r.h - t.height) / 2, enabled() ? s.text : s.textDisabled, s.textScale);
}

bool Button::mousePress(const MouseEvent &event)
{
    return event.button == SDL_BUTTON_LEFT;
}

bool Button::mouseRelease(const MouseEvent &event)
{
    Rect r = geometry();
    if (Rect{ 0, 0, r.w, r.h }.contains(event.x, event.y) && onClicked)
        onClicked();
    return true;
}

bool Button::keyPress(const KeyEvent &event)
{
    if (!isActivateKey(event))
        return false;
    if (onClicked)
        onClicked();
    return true;
}

bool Button::focusable() const
{
    return true;
}

// CheckBox

CheckBox::CheckBox(std::string_view text, bool checked):
    m_text(text),
    m_checked(checked)
{
}

void CheckBox::setText(std::string_view text)
{
    if (text != m_text.string()) {
        m_text.setString(text);
        markLayoutDirty();
    }
}

const std::string &CheckBox::text() const
{
    return m_text.string();
}

void CheckBox::setChecked(bool checked)
{
    m_checked = checked;
}

bool CheckBox::checked() const
{
    return m_checked;
}

int CheckBox::boxSize() const
{
    return FONT_SIZE * style().textScale;
}

Size CheckBox::sizeHint() const
{
    const GuiStyle &s = style();
    Size t = scaled(m_text.size(), s.textScale);
    int box = boxSize();
    int w = box + (t.width > 0 ? s.spacing + t.width : 0);
    return { w, std::max(box, t.height) };
}

void CheckBox::draw(GuiPainter &painter)
{
    const GuiStyle &s = style();
    Rect r = screenRect();
    int box = boxSize();
    Rect boxRect = { r.x, r.y + (r.h - box) / 2, box, box };

    bool active = enabled();
    painter.drawRect(boxRect, !active ? s.buttonDisabled : (hovered() ? s.buttonHover : s.checkBox),
                     focused() ? s.focus : s.panelBorder, s.border);

    if (m_checked) {
        int inset = box / 4;
        painter.fillRect({ boxRect.x + inset, boxRect.y + inset, box - 2 * inset, box - 2 * inset },
                         active ? s.checkMark : glm::vec4(s.textDisabled, 1.0f));
    }

    Size t = scaled(m_text.size(), s.textScale);
    painter.text(m_text, r.x + box + s.spacing, r.y + (r.h - t.height) / 2,
                 active ? s.text : s.textDisabled, s.textScale);
}

void CheckBox::toggle()
{
    m_checked = !m_checked;
    if (onToggled)
        onToggled(m_checked);
}

bool CheckBox::mousePress(const MouseEvent &event)
{
    return event.button == SDL_BUTTON_LEFT;
}

bool CheckBox::mouseRelease(const MouseEvent &event)
{
    Rect r = geometry();
    if (Rect{ 0, 0, r.w, r.h }.contains(event.x, event.y))
        toggle();
    return true;
}

bool CheckBox::keyPress(const KeyEvent &event)
{
    if (!isActivateKey(event))
        return false;
    toggle();
    return true;
}

bool CheckBox::focusable() const
{
    return true;
}

// BoxLayout

BoxLayout::BoxLayout(Direction direction):
    m_padFromStyle(false),
    m_direction(direction),
    m_spacing(-1),
    m_padding(-1)
{
}

void BoxLayout::setSpacing(int spacing)
{
    m_spacing = spacing;
    markLayoutDirty();
}

void BoxLayout::setPadding(int padding)
{
    m_padding = padding;
    markLayoutDirty();
}

int BoxLayout::spacing() const
{
    return m_spacing >= 0 ? m_spacing : style().spacing;
}

int BoxLayout::padding() const
{
    if (m_padding >= 0)
        return m_padding;
    return m_padFromStyle ? style().padding : 0;
}

Size BoxLayout::sizeHint() const
{
    bool vertical = m_direction == Direction::Vertical;
    int along = 0;
    int across = 0;
    int count = 0;

    for (const auto &c : children()) {
        if (!c->visible())
            continue;
        Size s = c->sizeHint();
        along += vertical ? s.height : s.width;
        across = std::max(across, vertical ? s.width : s.height);
        ++count;
    }

    if (count > 1)
        along += spacing() * (count - 1);

    int pad = 2 * padding();
    return vertical ? Size{ across + pad, along + pad } : Size{ along + pad, across + pad };
}

void BoxLayout::layout()
{
    bool vertical = m_direction == Direction::Vertical;
    int pad = padding();
    int sp = spacing();
    Rect g = geometry();
    int innerW = std::max(0, g.w - 2 * pad);
    int innerH = std::max(0, g.h - 2 * pad);
    int pos = pad;

    for (const auto &c : children()) {
        if (!c->visible())
            continue;
        Size s = c->sizeHint();
        if (vertical) {
            place(c.get(), { pad, pos, innerW, s.height });
            pos += s.height + sp;
        } else {
            place(c.get(), { pos, pad, s.width, innerH });
            pos += s.width + sp;
        }
        c->layout();
    }
}

// Panel

Panel::Panel(Direction direction):
    BoxLayout(direction)
{
    m_padFromStyle = true;
}

void Panel::draw(GuiPainter &painter)
{
    const GuiStyle &s = style();
    Rect r = screenRect();
    painter.drawRect(r, s.panel, s.panelBorder, s.border);
    drawChildren(painter);
}

// ScrollArea

ScrollArea::ScrollArea():
    m_preferred({ 0, 0 }),
    m_scroll(0),
    m_contentHeight(0),
    m_wheelRemainder(0.0f),
    m_dragging(false),
    m_dragOffset(0)
{
}

Widget *ScrollArea::content() const
{
    return children().empty() ? nullptr : children().front().get();
}

void ScrollArea::setPreferredSize(Size size)
{
    m_preferred = size;
    markLayoutDirty();
}

void ScrollArea::setScrollOffset(int offset)
{
    if (offset != m_scroll) {
        m_scroll = offset;
        markLayoutDirty();
    }
}

int ScrollArea::scrollOffset() const
{
    return m_scroll;
}

int ScrollArea::maxScrollOffset() const
{
    return std::max(0, m_contentHeight - geometry().h);
}

bool ScrollArea::overflowing() const
{
    return m_contentHeight > geometry().h;
}

void ScrollArea::ensureVisible(Widget *descendant)
{
    Widget *c = content();
    if (!c || !descendant)
        return;

    // Position within the content, independent of the current scroll offset
    Rect d = descendant->screenRect();
    int top = d.y - c->screenRect().y;
    int bottom = top + d.h;
    int viewH = geometry().h;

    if (top < m_scroll)
        setScrollOffset(top);
    else if (bottom > m_scroll + viewH)
        setScrollOffset(std::min(top, bottom - viewH));
}

Size ScrollArea::sizeHint() const
{
    Widget *c = content();
    Size hint = c && c->visible() ? c->sizeHint() : Size{ 0, 0 };
    return { m_preferred.width > 0 ? m_preferred.width : hint.width + style().scrollbarWidth,
             m_preferred.height > 0 ? m_preferred.height : hint.height };
}

void ScrollArea::layout()
{
    Widget *c = content();
    if (!c || !c->visible()) {
        m_contentHeight = 0;
        m_scroll = 0;
        return;
    }

    Rect g = geometry();
    m_contentHeight = c->sizeHint().height;
    m_scroll = std::clamp(m_scroll, 0, maxScrollOffset());

    int width = overflowing() ? std::max(0, g.w - style().scrollbarWidth) : g.w;
    place(c, { 0, -m_scroll, width, m_contentHeight });
    c->layout();
}

Rect ScrollArea::thumbRect() const
{
    Rect g = geometry();
    int sbw = style().scrollbarWidth;
    if (!overflowing() || g.h <= 0)
        return { g.w - sbw, 0, sbw, g.h };

    int thumbH = std::max(2 * sbw, static_cast<int>(static_cast<long long>(g.h) * g.h / m_contentHeight));
    thumbH = std::min(thumbH, g.h);
    int maxScroll = maxScrollOffset();
    int thumbY = maxScroll > 0 ? static_cast<int>(static_cast<long long>(g.h - thumbH) * m_scroll / maxScroll) : 0;
    return { g.w - sbw, thumbY, sbw, thumbH };
}

void ScrollArea::draw(GuiPainter &painter)
{
    Rect r = screenRect();
    painter.pushClip(r);
    drawChildren(painter);
    painter.popClip();

    if (overflowing()) {
        const GuiStyle &s = style();
        Rect thumb = thumbRect();
        painter.fillRect({ r.x + thumb.x, r.y, thumb.w, r.h }, s.scrollTrack);
        painter.fillRect({ r.x + thumb.x, r.y + thumb.y, thumb.w, thumb.h },
                         m_dragging || hovered() ? s.scrollThumbHover : s.scrollThumb);
    }
}

bool ScrollArea::mousePress(const MouseEvent &event)
{
    // Only the scrollbar takes presses; the rest of the viewport belongs to the content
    Rect thumb = thumbRect();
    if (event.button != SDL_BUTTON_LEFT || !overflowing() || event.x < thumb.x)
        return false;

    if (thumb.contains(event.x, event.y)) {
        m_dragging = true;
        m_dragOffset = event.y - thumb.y;
    } else {
        // Page towards the click
        int page = geometry().h;
        setScrollOffset(m_scroll + (event.y < thumb.y ? -page : page));
    }
    return true;
}

bool ScrollArea::mouseMove(const MouseEvent &event)
{
    if (!m_dragging)
        return false;

    Rect thumb = thumbRect();
    int travel = geometry().h - thumb.h;
    if (travel > 0) {
        int thumbY = std::clamp(event.y - m_dragOffset, 0, travel);
        setScrollOffset(static_cast<int>(static_cast<long long>(thumbY) * maxScrollOffset() / travel));
    }
    return true;
}

bool ScrollArea::mouseRelease(const MouseEvent &)
{
    m_dragging = false;
    return true;
}

bool ScrollArea::mouseWheel(const WheelEvent &event)
{
    // Not accepting lets an enclosing scroll area take the wheel instead
    if (!overflowing())
        return false;

    const GuiStyle &s = style();
    m_wheelRemainder -= event.dy * static_cast<float>(s.scrollLines * FONT_SIZE * s.textScale);
    float whole = std::trunc(m_wheelRemainder);
    m_wheelRemainder -= whole;
    setScrollOffset(std::clamp(m_scroll + static_cast<int>(whole), 0, maxScrollOffset()));
    return true;
}

bool ScrollArea::keyPress(const KeyEvent &event)
{
    if (!overflowing())
        return false;

    int page = geometry().h;
    switch (event.key) {
        case SDLK_PAGEUP:
            setScrollOffset(std::max(0, m_scroll - page));
            return true;
        case SDLK_PAGEDOWN:
            setScrollOffset(std::min(maxScrollOffset(), m_scroll + page));
            return true;
        case SDLK_HOME:
            setScrollOffset(0);
            return true;
        case SDLK_END:
            setScrollOffset(maxScrollOffset());
            return true;
        default:
            return false;
    }
}

// Overlay

Overlay::Overlay():
    m_pressOutside(false)
{
    setPlacement(Placement::Fill);
}

void Overlay::draw(GuiPainter &painter)
{
    painter.fillRect(screenRect(), style().overlay);
    drawChildren(painter);
}

bool Overlay::insideChild(int x, int y) const
{
    for (const auto &c : children()) {
        if (c->visible() && c->geometry().contains(x, y))
            return true;
    }
    return false;
}

bool Overlay::mousePress(const MouseEvent &event)
{
    // Swallow every press that reaches the overlay, so nothing behind it reacts
    m_pressOutside = !insideChild(event.x, event.y);
    return true;
}

bool Overlay::mouseRelease(const MouseEvent &event)
{
    bool dismiss = m_pressOutside && !insideChild(event.x, event.y);
    m_pressOutside = false;
    if (dismiss && onDismiss)
        onDismiss();
    return true;
}

bool Overlay::mouseWheel(const WheelEvent &)
{
    return true;
}

bool Overlay::keyPress(const KeyEvent &event)
{
    if (event.key != SDLK_ESCAPE)
        return false;
    if (onDismiss)
        onDismiss();
    return true;
}

} // namespace mly
