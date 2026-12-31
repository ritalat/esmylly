#pragma once

#include "api_decl.hh"
#include "esmylly.hh"
#include "shader.hh"
#include "text_bitmap.hh"

#include "glm/glm.hpp"
#include "SDL3/SDL.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mly {

class Gui;
class Overlay;
class ScrollArea;

struct Rect
{
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;

    bool contains(int px, int py) const
    {
        return px >= x && py >= y && px < x + w && py < y + h;
    }

    bool empty() const
    {
        return w <= 0 || h <= 0;
    }

    Rect intersected(const Rect &o) const
    {
        int x0 = std::max(x, o.x);
        int y0 = std::max(y, o.y);
        int x1 = std::min(x + w, o.x + o.w);
        int y1 = std::min(y + h, o.y + o.h);
        return { x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0) };
    }

    bool intersects(const Rect &o) const
    {
        return !intersected(o).empty();
    }
};

// Mouse position is relative to the receiving widget's top-left corner
struct MouseEvent
{
    int x;
    int y;
    int button;
};

// Wheel deltas as SDL reports them (positive dy scrolls up/away), with flipped wheels already normalized
struct WheelEvent
{
    int x;
    int y;
    float dx;
    float dy;
};

struct KeyEvent
{
    SDL_Scancode scancode;
    SDL_Keycode key;
    SDL_Keymod mod;
};

struct GuiStyle
{
    glm::vec3 text = glm::vec3(0.92f, 0.92f, 0.92f);
    glm::vec3 textDisabled = glm::vec3(0.5f, 0.5f, 0.5f);
    glm::vec4 button = glm::vec4(0.24f, 0.26f, 0.31f, 1.0f);
    glm::vec4 buttonHover = glm::vec4(0.32f, 0.35f, 0.42f, 1.0f);
    glm::vec4 buttonPressed = glm::vec4(0.17f, 0.40f, 0.68f, 1.0f);
    glm::vec4 buttonDisabled = glm::vec4(0.18f, 0.18f, 0.20f, 1.0f);
    glm::vec4 focus = glm::vec4(0.35f, 0.65f, 1.0f, 1.0f);
    glm::vec4 panel = glm::vec4(0.07f, 0.08f, 0.10f, 0.80f);
    glm::vec4 panelBorder = glm::vec4(0.34f, 0.36f, 0.42f, 1.0f);
    glm::vec4 checkBox = glm::vec4(0.14f, 0.15f, 0.18f, 1.0f);
    glm::vec4 checkMark = glm::vec4(0.35f, 0.65f, 1.0f, 1.0f);
    // Dims everything behind a modal Overlay
    glm::vec4 overlay = glm::vec4(0.0f, 0.0f, 0.0f, 0.45f);
    glm::vec4 scrollTrack = glm::vec4(0.12f, 0.13f, 0.16f, 1.0f);
    glm::vec4 scrollThumb = glm::vec4(0.34f, 0.36f, 0.42f, 1.0f);
    glm::vec4 scrollThumbHover = glm::vec4(0.46f, 0.49f, 0.57f, 1.0f);
    // Integer so glyphs stay pixel-exact
    int textScale = 2;
    int padding = 6;
    int spacing = 6;
    int border = 1;
    int scrollbarWidth = 10;
    // Text lines scrolled per mouse wheel notch
    int scrollLines = 3;
};

// Flat-colored rectangles and cached text, drawn as a 2D overlay between begin() and end()
class MYLLY_API GuiPainter
{
public:
    GuiPainter(int w, int h);
    ~GuiPainter();
    GuiPainter(const GuiPainter &) = delete;
    GuiPainter &operator=(const GuiPainter &) = delete;
    void setViewport(int w, int h);
    // Saves blend/depth/cull/scissor state and sets up overlay drawing; end() restores it
    void begin();
    void end();
    // Restricts drawing to r intersected with the current clip, until the matching popClip()
    void pushClip(Rect r);
    void popClip();
    // The current clip, or the whole viewport when nothing is clipped
    Rect clipRect() const;
    // Fills r and draws a border borderWidth pixels wide along the inside of its edges, composited over the
    // fill, all in a single draw call. Transparent colors leave their pixels untouched.
    void drawRect(Rect r, const glm::vec4 &fill, const glm::vec4 &border = glm::vec4(0.0f), int borderWidth = 0);
    void fillRect(Rect r, const glm::vec4 &color);
    void strokeRect(Rect r, const glm::vec4 &color, int thickness = 1);
    void text(const TextBuffer &text, int x, int y, const glm::vec3 &color, int scale);

private:
    TextRendererLatin1 m_text;
    Shader m_rectShader;
    unsigned int m_rectVAO;
    unsigned int m_rectVBO;
    void applyClip();

    glm::mat4 m_projection;
    int m_viewportWidth;
    int m_viewportHeight;
    std::vector<Rect> m_clipStack;
    bool m_savedBlend;
    bool m_savedDepthTest;
    bool m_savedCullFace;
    bool m_savedScissorTest;
    int m_savedScissorBox[4];
};

// How a plain Widget container positions a child (box layouts ignore this and place children themselves)
enum class Placement
{
    // At the child's setPosition() position, sized to its hint unless the size was fixed
    Position,
    // Centered in the parent, sized to its hint unless the size was fixed
    Center,
    // Covering the whole parent
    Fill
};

class MYLLY_API Widget
{
public:
    Widget();
    virtual ~Widget();
    Widget(const Widget &) = delete;
    Widget &operator=(const Widget &) = delete;

    // Creates a child owned by this widget and returns a non-owning pointer to it
    template<typename T, typename... Args>
    T *add(Args &&...args)
    {
        auto child = std::make_unique<T>(std::forward<Args>(args)...);
        T *ptr = child.get();
        adopt(std::move(child));
        return ptr;
    }
    // Detaches and destroys a child. During Gui::event() the destruction is deferred until event dispatch
    // finishes, so a widget's callback may remove the widget itself.
    void remove(Widget *child);
    // Removes all children, with the same deferred destruction as remove()
    void clear();
    Widget *parent() const;
    const std::vector<std::unique_ptr<Widget>> &children() const;
    // The Gui this widget is attached to, or nullptr if it isn't in a Gui's tree
    Gui *gui() const;

    // Geometry is relative to the parent. A widget placed with setPosition() only, inside a plain Widget
    // container, is sized to its sizeHint() on every layout; setGeometry()/setSize() fix the size.
    // Box layouts ignore both and place their children themselves.
    void setGeometry(Rect r);
    void setPosition(int x, int y);
    void setSize(int w, int h);
    Rect geometry() const;
    Rect screenRect() const;
    void setPlacement(Placement placement);
    Placement placement() const;

    void setVisible(bool visible);
    bool visible() const;
    void setEnabled(bool enabled);
    // False if this widget or any ancestor is disabled
    bool enabled() const;

    bool hovered() const;
    bool pressed() const;
    bool focused() const;

    virtual Size sizeHint() const;
    // Positions children; called by the Gui when the layout is dirty, after this widget's own geometry is set
    virtual void layout();
    virtual void draw(GuiPainter &painter);
    // Requests a relayout before the next draw, e.g. after text changes size
    void markLayoutDirty();

    // Deepest visible widget containing (x, y) in this widget's coordinates; this if no child matches,
    // nullptr if the point is outside this widget
    Widget *childAt(int x, int y);

protected:
    // Input hooks; return true to accept the event. Unaccepted mouse presses bubble to the parent, and the
    // widget accepting a press receives the following moves and the release (an implicit grab).
    virtual bool mousePress(const MouseEvent &event);
    virtual bool mouseRelease(const MouseEvent &event);
    virtual bool mouseMove(const MouseEvent &event);
    // Delivered to the widget under the cursor and bubbled to its parents until accepted
    virtual bool mouseWheel(const WheelEvent &event);
    // Delivered to the focused widget (or the topmost Overlay, see Gui) and bubbled until accepted
    virtual bool keyPress(const KeyEvent &event);
    virtual void hoverChanged(bool hovered);
    virtual bool focusable() const;

    void drawChildren(GuiPainter &painter);
    const GuiStyle &style() const;
    // Sets a child's geometry without fixing its size, for layouts
    static void place(Widget *child, Rect r);

private:
    friend class Gui;
    void adopt(std::unique_ptr<Widget> child);
    bool shown() const;

    Widget *m_parent;
    Gui *m_gui;
    Rect m_geometry;
    Placement m_placement;
    bool m_fixedSize;
    bool m_visible;
    bool m_enabled;
    std::vector<std::unique_ptr<Widget>> m_children;
};

class MYLLY_API Gui
{
public:
    explicit Gui(EsMylly *app);
    ~Gui();
    Gui(const Gui &) = delete;
    Gui &operator=(const Gui &) = delete;

    // Covers the whole framebuffer; add top-level widgets to it and place them with setPosition()
    Widget &root();
    // Returns true if the GUI consumed the event and the application shouldn't act on it too. Window
    // resize events are never consumed. Key presses go to the focused widget and bubble up to its parents;
    // while an Overlay is shown, keys that would otherwise go nowhere or to a widget behind it go to the
    // overlay instead. The key release of a consumed key press is consumed too. Mouse presses clear the
    // keyboard focus; only Tab moves it onto a widget.
    bool event(const SDL_Event *event);
    void draw();

    // Call root().markLayoutDirty() after changing metrics
    GuiStyle style;

    Widget *hoveredWidget() const;
    Widget *pressedWidget() const;
    Widget *focusWidget() const;
    void setFocus(Widget *widget);

private:
    friend class Widget;
    void ensureLayout();
    void updateSize();
    void forgetTree(Widget *widget);
    void setHovered(Widget *widget);
    void updateHover(int x, int y, bool buttonsHeld);
    void focusNext(bool reverse);
    void scrollIntoView(Widget *widget);
    Overlay *topOverlay() const;
    void toFramebuffer(float wx, float wy, int &x, int &y) const;

    EsMylly *m_app;
    GuiPainter m_painter;
    std::unique_ptr<Widget> m_root;
    Widget *m_hovered;
    Widget *m_pressed;
    Widget *m_focused;
    int m_pressedButton;
    bool m_layoutDirty;
    bool m_dispatching;
    std::vector<std::unique_ptr<Widget>> m_janitor;
    std::vector<bool> m_consumedKeys;
};

class MYLLY_API Label: public Widget
{
public:
    explicit Label(std::string_view text = {});
    void setText(std::string_view text);
    const std::string &text() const;
    // Overrides the style's text color
    void setColor(glm::vec3 color);
    Size sizeHint() const override;
    void draw(GuiPainter &painter) override;

private:
    TextBuffer m_text;
    std::optional<glm::vec3> m_color;
};

class MYLLY_API Button: public Widget
{
public:
    enum class Alignment
    {
        Left,
        Center
    };

    explicit Button(std::string_view text = {});
    void setText(std::string_view text);
    const std::string &text() const;
    // A flat button only draws a background while hovered or pressed, e.g. for list entries
    void setFlat(bool flat);
    void setTextAlignment(Alignment alignment);
    Size sizeHint() const override;
    void draw(GuiPainter &painter) override;

    // Left click released inside the button, or Space/Enter while focused
    std::function<void()> onClicked;

protected:
    bool mousePress(const MouseEvent &event) override;
    bool mouseRelease(const MouseEvent &event) override;
    bool keyPress(const KeyEvent &event) override;
    bool focusable() const override;

private:
    TextBuffer m_text;
    bool m_flat;
    Alignment m_alignment;
};

class MYLLY_API CheckBox: public Widget
{
public:
    explicit CheckBox(std::string_view text = {}, bool checked = false);
    void setText(std::string_view text);
    const std::string &text() const;
    // Doesn't call onToggled
    void setChecked(bool checked);
    bool checked() const;
    Size sizeHint() const override;
    void draw(GuiPainter &painter) override;

    // Called with the new state when the user toggles the box
    std::function<void(bool)> onToggled;

protected:
    bool mousePress(const MouseEvent &event) override;
    bool mouseRelease(const MouseEvent &event) override;
    bool keyPress(const KeyEvent &event) override;
    bool focusable() const override;

private:
    void toggle();
    int boxSize() const;

    TextBuffer m_text;
    bool m_checked;
};

// Stacks visible children along one axis at their size hints, stretching them to fill the other axis
class MYLLY_API BoxLayout: public Widget
{
public:
    enum class Direction
    {
        Horizontal,
        Vertical
    };

    explicit BoxLayout(Direction direction);
    // Negative values use the defaults: style spacing, and no padding (style padding for Panel)
    void setSpacing(int spacing);
    void setPadding(int padding);
    int spacing() const;
    int padding() const;
    Size sizeHint() const override;
    void layout() override;

protected:
    bool m_padFromStyle;

private:
    Direction m_direction;
    int m_spacing;
    int m_padding;
};

class MYLLY_API VBox: public BoxLayout
{
public:
    VBox(): BoxLayout(Direction::Vertical) {}
};

class MYLLY_API HBox: public BoxLayout
{
public:
    HBox(): BoxLayout(Direction::Horizontal) {}
};

// A box layout with a background and border, padded by the style's padding by default
class MYLLY_API Panel: public BoxLayout
{
public:
    explicit Panel(Direction direction = Direction::Vertical);
    void draw(GuiPainter &painter) override;
};

// Shows part of a single content widget, scrolled vertically with the mouse wheel, a draggable scrollbar, or
// PageUp/PageDown/Home/End while a widget inside it has focus. Content outside the viewport is clipped and
// skipped when drawing.
class MYLLY_API ScrollArea: public Widget
{
public:
    ScrollArea();

    // Replaces the content with a new widget owned by the scroll area, and scrolls back to the top
    template<typename T, typename... Args>
    T *setContent(Args &&...args)
    {
        clear();
        m_scroll = 0;
        return add<T>(std::forward<Args>(args)...);
    }
    Widget *content() const;

    // The size this widget asks its layout for; a zero dimension falls back to the content's size
    void setPreferredSize(Size size);
    // Applied (and clamped to the content) on the next layout
    void setScrollOffset(int offset);
    int scrollOffset() const;
    int maxScrollOffset() const;
    // Scrolls just enough to show a descendant; needs an up to date layout
    void ensureVisible(Widget *descendant);

    Size sizeHint() const override;
    void layout() override;
    void draw(GuiPainter &painter) override;

protected:
    bool mousePress(const MouseEvent &event) override;
    bool mouseRelease(const MouseEvent &event) override;
    bool mouseMove(const MouseEvent &event) override;
    bool mouseWheel(const WheelEvent &event) override;
    bool keyPress(const KeyEvent &event) override;

private:
    bool overflowing() const;
    Rect thumbRect() const;

    Size m_preferred;
    int m_scroll;
    int m_contentHeight;
    float m_wheelRemainder;
    bool m_dragging;
    int m_dragOffset;
};

// A full-parent layer for modal dialogs: dims what's behind it, swallows all mouse input that its children
// don't take, and calls onDismiss on Escape or a click (press and release) outside its children. Add it to
// the Gui's root last so it's on top, put the dialog in it with Placement::Center, and toggle it with
// setVisible().
class MYLLY_API Overlay: public Widget
{
public:
    Overlay();
    void draw(GuiPainter &painter) override;

    std::function<void()> onDismiss;

protected:
    bool mousePress(const MouseEvent &event) override;
    bool mouseRelease(const MouseEvent &event) override;
    bool mouseWheel(const WheelEvent &event) override;
    bool keyPress(const KeyEvent &event) override;

private:
    bool insideChild(int x, int y) const;

    bool m_pressOutside;
};

} // namespace mly
