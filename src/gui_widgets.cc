#include "gui.hh"

#include "text_bitmap.hh"

#include "SDL3/SDL.h"

#include <algorithm>
#include <string>
#include <string_view>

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
    m_text(text)
{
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

    glm::vec4 bg = s.button;
    if (!enabled())
        bg = s.buttonDisabled;
    else if (pressed() && hovered())
        bg = s.buttonPressed;
    else if (hovered() || pressed())
        bg = s.buttonHover;

    painter.drawRect(r, bg, s.focus, focused() ? s.border : 0);

    Size t = scaled(m_text.size(), s.textScale);
    painter.text(m_text, r.x + (r.w - t.width) / 2, r.y + (r.h - t.height) / 2,
                 enabled() ? s.text : s.textDisabled, s.textScale);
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
