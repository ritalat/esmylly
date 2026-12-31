#include "camera.hh"
#include "camera_orbit.hh"
#include "esmylly.hh"
#include "esmylly_main.hh"
#include "gui.hh"
#include "himmeli.hh"
#include "model.hh"
#include "path.hh"
#include "shader_set.hh"
#include "shape.hh"
#include "skybox.hh"
#include "text_bitmap.hh"
#include "texture.hh"

#include "glad/gles2.h"
#include "glm/glm.hpp"
#include "glm/gtc/matrix_transform.hpp"
#include "SDL3/SDL.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

using namespace mly;

const char *samplesRoot = "gltf-samples/Models";
const char *defaultModel = "gltf-samples/Models/Duck/glTF/Duck.gltf";
auto getModel = [](int argc, char *argv[]) -> std::string_view {
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]).substr(0, 2) != "--")
            return argv[i];
    }
    return defaultModel;
};

const char *hdriSkyImage = "derelict_airfield_02_1k.hdr";
const std::array<std::string_view, 6> cubemapSkyImages {
    "skybox_right.jpg",
    "skybox_left.jpg",
    "skybox_top.jpg",
    "skybox_bottom.jpg",
    "skybox_front.jpg",
    "skybox_back.jpg"
};

const float reflectionStrength = 0.3f;

// Light direction relative to the model, scaled by the model's size: above and to the right of the orbit camera's
// starting position in front of the model
const glm::vec3 lightOffset(2.0f, 3.0f, 3.0f);
const glm::vec3 up(0.0f, 1.0f, 0.0f);

// Shapes are framed from this far above (in degrees) rather than level with them, or a plane would be seen edge-on
const float shapeViewPitch = 25.0f;

// The built-in shapes the shape menu can show in place of the glTF model, at fixed sizes for now
struct ShapeChoice
{
    const char *name;
    std::unique_ptr<Shape> (*make)();
};

const ShapeChoice shapeChoices[] = {
    { "Box", []() { return Shape::box(glm::vec3(0.5f)); } },
    { "Sphere", []() { return Shape::sphere(0.5f); } },
    { "Capsule", []() { return Shape::capsule(0.25f, 0.25f); } },
    { "Plane", []() { return Shape::plane(glm::vec2(1.0f)); } },
};

static std::string lowercase(std::string s)
{
    for (char &c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

static bool isModelFile(const std::string &name)
{
    std::string ext = lowercase(std::filesystem::path(name).extension().string());
    return ext == ".gltf" || ext == ".glb";
}

static std::string formatError(std::string message, size_t columns, size_t maxLines)
{
    std::vector<std::string> lines;
    size_t start = 0;
    while (start <= message.size()) {
        size_t end = message.find('\n', start);
        std::string line = message.substr(start, end == std::string::npos ? std::string::npos : end - start);

        // Greedy word wrap; words longer than a line (e.g. paths) are split
        std::string current;
        size_t pos = 0;
        while (pos < line.size()) {
            size_t wordEnd = line.find(' ', pos);
            std::string word = line.substr(pos, wordEnd == std::string::npos ? std::string::npos : wordEnd - pos);
            pos = wordEnd == std::string::npos ? line.size() : wordEnd + 1;

            while (word.size() > columns) {
                if (!current.empty()) {
                    lines.push_back(current);
                    current.clear();
                }
                lines.push_back(word.substr(0, columns));
                word.erase(0, columns);
            }
            if (!current.empty() && current.size() + 1 + word.size() > columns) {
                lines.push_back(current);
                current.clear();
            }
            if (!word.empty())
                current += current.empty() ? word : " " + word;
        }
        if (!current.empty())
            lines.push_back(current);

        if (end == std::string::npos)
            break;
        start = end + 1;
    }

    if (lines.size() > maxLines) {
        lines.resize(maxLines);
        lines.back() = lines.back().substr(0, columns > 3 ? columns - 3 : 0) + "...";
    }

    std::string result;
    for (const std::string &line : lines)
        result += (result.empty() ? "" : "\n") + line;
    return result;
}

// Modal dialog for picking a model from the Khronos glTF sample assets
class SampleBrowser
{
public:
    // Returns an empty string on success, otherwise an error message
    using LoadFn = std::function<std::string(const std::string &path)>;

    SampleBrowser(Gui &gui, LoadFn load);
    // False when the sample assets aren't there, e.g. not downloaded, or in web builds
    static bool available();
    // Opens in the folder of the given model when it's inside the samples folder
    void open(const std::string &currentModel);
    void close();
    bool isOpen() const;
    void resize(Size fb);

private:
    void showDirectory(const std::filesystem::path &dir);
    void choose(const std::filesystem::path &file);
    void showError(const std::string &message);

    Gui &m_gui;
    LoadFn m_load;
    Overlay *m_overlay;
    Button *m_up;
    Label *m_path;
    ScrollArea *m_list;
    Label *m_error;
    // Paths are relative to the data directory, as Himmeli expects
    std::filesystem::path m_root;
    std::filesystem::path m_current;
    size_t m_columns;
};

SampleBrowser::SampleBrowser(Gui &gui, LoadFn load):
    m_gui(gui),
    m_load(std::move(load)),
    m_root(samplesRoot),
    m_current(samplesRoot),
    m_columns(40)
{
    m_overlay = m_gui.root().add<Overlay>();
    m_overlay->setVisible(false);
    m_overlay->onDismiss = [this]() { close(); };

    Panel *dialog = m_overlay->add<Panel>();
    dialog->setPlacement(Placement::Center);
    dialog->add<Label>("Select sample");

    HBox *nav = dialog->add<HBox>();
    m_up = nav->add<Button>("..");
    m_up->onClicked = [this]() { showDirectory(m_current.parent_path()); };
    m_path = nav->add<Label>();

    m_list = dialog->add<ScrollArea>();

    m_error = dialog->add<Label>();
    m_error->setColor(glm::vec3(1.0f, 0.45f, 0.4f));
    m_error->setVisible(false);

    Button *closeButton = dialog->add<Button>("Close");
    closeButton->onClicked = [this]() { close(); };
}

bool SampleBrowser::available()
{
    std::error_code ec;
    return std::filesystem::is_directory(getPath(samplesRoot), ec);
}

void SampleBrowser::open(const std::string &currentModel)
{
    std::filesystem::path folder = std::filesystem::path(currentModel).lexically_normal().parent_path();
    std::filesystem::path relative = folder.lexically_relative(m_root);
    std::error_code ec;
    bool inside = !folder.empty() && !relative.empty() && *relative.begin() != ".." &&
                  std::filesystem::is_directory(getPath(folder.generic_string()), ec);

    showError({});
    showDirectory(inside ? folder : m_root);
    m_overlay->setVisible(true);
    m_gui.setFocus(nullptr);
}

void SampleBrowser::close()
{
    m_overlay->setVisible(false);
}

bool SampleBrowser::isOpen() const
{
    return m_overlay->visible();
}

void SampleBrowser::resize(Size fb)
{
    const GuiStyle &s = m_gui.style;
    int glyph = FONT_SIZE * s.textScale;
    // Room for the longest sample names (30 characters), within the window
    int width = std::min(44 * glyph + 2 * s.padding + s.scrollbarWidth, fb.width * 9 / 10 - 2 * s.padding);
    int height = fb.height * 6 / 10;
    m_list->setPreferredSize({ std::max(width, 10 * glyph), std::max(height, 4 * glyph) });
    m_columns = static_cast<size_t>(std::max(10, (width - 2 * s.padding - s.scrollbarWidth) / glyph));
}

void SampleBrowser::showDirectory(const std::filesystem::path &dir)
{
    struct Entry
    {
        std::string name;
        bool directory;
    };

    std::vector<Entry> entries;
    std::error_code ec;
    std::filesystem::directory_iterator it(getPath(dir.generic_string()), ec);
    for (; !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) {
        std::error_code typeError;
        entries.push_back({ it->path().filename().string(), it->is_directory(typeError) });
    }
    if (ec) {
        showError("Can't list " + dir.generic_string() + ": " + ec.message());
        return;
    }

    std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
        if (a.directory != b.directory)
            return a.directory;
        return lowercase(a.name) < lowercase(b.name);
    });

    m_current = dir;
    m_up->setEnabled(dir.lexically_normal() != m_root.lexically_normal());

    std::filesystem::path shown = m_root.filename() / dir.lexically_relative(m_root);
    std::string shownText = shown.lexically_normal().generic_string();
    if (shownText.empty() || shownText.back() != '/')
        shownText += '/';
    m_path->setText(shownText);

    // Rebuilding the list from inside one of its own entries' onClicked is fine: removed widgets are only
    // destroyed once the event has been handled
    VBox *content = m_list->setContent<VBox>();
    content->setSpacing(0);
    for (const Entry &entry : entries) {
        Button *item = content->add<Button>(entry.directory ? entry.name + "/" : entry.name);
        item->setFlat(true);
        item->setTextAlignment(Button::Alignment::Left);

        std::filesystem::path path = dir / entry.name;
        if (entry.directory)
            item->onClicked = [this, path]() { showError({}); showDirectory(path); };
        else if (isModelFile(entry.name))
            item->onClicked = [this, path]() { choose(path); };
        else
            item->setEnabled(false);
    }
    if (entries.empty()) {
        Label *empty = content->add<Label>("(empty)");
        empty->setEnabled(false);
    }
}

void SampleBrowser::choose(const std::filesystem::path &file)
{
    std::string error = m_load(file.generic_string());
    if (error.empty())
        close();
    else
        showError(error);
}

void SampleBrowser::showError(const std::string &message)
{
    m_error->setText(formatError(message, m_columns, 6));
    m_error->setVisible(!message.empty());
}

struct CameraUBO
{
    glm::mat4 view;
    glm::mat4 projection;
};

struct SceneUBO
{
    glm::vec4 lightPos;
    glm::vec4 viewPos;
};

struct EnvironmentUBO
{
    float strength;
    float pad0;
    float pad1;
    float pad2;
};

// Modal menu for showing one of the built-in shapes in place of the glTF model, or going back to the model
class ShapeMenu
{
public:
    ShapeMenu(Gui &gui, std::function<void(const ShapeChoice &)> showShape, std::function<void()> showGltf);
    // gltfName labels the entry going back to the last glTF model
    void open(const std::string &gltfName);
    void close();
    bool isOpen() const;

private:
    Gui &m_gui;
    Overlay *m_overlay;
    Button *m_gltf;
};

ShapeMenu::ShapeMenu(Gui &gui, std::function<void(const ShapeChoice &)> showShape, std::function<void()> showGltf):
    m_gui(gui)
{
    m_overlay = m_gui.root().add<Overlay>();
    m_overlay->setVisible(false);
    m_overlay->onDismiss = [this]() { close(); };

    Panel *menu = m_overlay->add<Panel>();
    menu->setPlacement(Placement::Center);
    menu->add<Label>("Select shape");

    auto addItem = [menu](std::string_view text) {
        Button *item = menu->add<Button>(text);
        item->setFlat(true);
        item->setTextAlignment(Button::Alignment::Left);
        return item;
    };

    for (const ShapeChoice &choice : shapeChoices)
        addItem(choice.name)->onClicked = [this, showShape, &choice]() { close(); showShape(choice); };

    m_gltf = addItem({});
    m_gltf->onClicked = [this, showGltf]() { close(); showGltf(); };
}

void ShapeMenu::open(const std::string &gltfName)
{
    m_gltf->setText("glTF: " + gltfName);
    m_overlay->setVisible(true);
    m_gui.setFocus(nullptr);
}

void ShapeMenu::close()
{
    m_overlay->setVisible(false);
}

bool ShapeMenu::isOpen() const
{
    return m_overlay->visible();
}

class GltfViewES3: public EsMylly
{
public:
    GltfViewES3(int argc, char *argv[]);
    virtual SDL_AppResult event(SDL_Event *event);
    virtual SDL_AppResult iterate();

private:
    // Returns an empty string on success; on failure the current model stays
    std::string loadModel(const std::string &path);
    void setModel(std::unique_ptr<Himmeli> model, const std::string &path);
    void showGltf();
    void showShape(const ShapeChoice &choice);
    // Displays the node, which is m_gltf or m_shape, framing the camera on it
    void show(Node &node, const std::string &name, bool fromAbove);
    void frameCamera();
    void syncFreeCamera();
    void setFreeCamera(bool free);
    void swapSkybox();
    // Whether a modal dialog or menu is taking the input
    bool dialogOpen() const;

    CameraOrbit m_orbit;
    Camera m_freeCam;
    bool m_freeMode;
    ShaderSet m_shaders;
    // With reflections of the skybox
    ShaderSet m_envShaders;
    unsigned int m_cameraUBO;
    unsigned int m_sceneUBO;
    unsigned int m_environmentUBO;
    Skybox m_hdriSky;
    // Loaded when first swapped to, as its large images take a while
    std::unique_ptr<Skybox> m_cubemapSky;
    // Whichever of the two is in use
    Skybox *m_skybox;
    bool m_showSkybox;
    bool m_reflections;
    // The last glTF model loaded, kept while a shape is shown in its place
    std::unique_ptr<Himmeli> m_gltf;
    std::string m_modelPath;
    std::unique_ptr<Shape> m_shape;
    // Whichever of the two is shown
    Node *m_model;
    bool m_viewFromAbove;
    glm::vec3 m_modelCenter;
    float m_modelRadius;
    float m_rotationAngle;
    uint64_t m_lastFrameTicks;
    bool m_autoRotate;
    Gui m_gui;
    Label *m_modelLabel;
    Label *m_fpsLabel;
    Label *m_cameraLabel;
    uint64_t m_fpsWindowStart;
    int m_fpsFrames;
    std::unique_ptr<SampleBrowser> m_browser;
    std::unique_ptr<ShapeMenu> m_shapeMenu;
};

GltfViewES3::GltfViewES3(int argc, char *argv[]):
    EsMylly(argc, argv),
    m_orbit(this),
    m_freeCam(this),
    m_freeMode(false),
    m_cameraUBO(0),
    m_sceneUBO(0),
    m_environmentUBO(0),
    m_hdriSky(hdriSkyImage),
    m_skybox(&m_hdriSky),
    m_showSkybox(true),
    m_reflections(false),
    m_model(nullptr),
    m_viewFromAbove(false),
    m_modelCenter(0.0f),
    m_modelRadius(1.0f),
    m_rotationAngle(0.0f),
    m_lastFrameTicks(0),
    m_autoRotate(true),
    m_gui(this),
    m_modelLabel(nullptr),
    m_fpsLabel(nullptr),
    m_cameraLabel(nullptr),
    m_fpsWindowStart(0),
    m_fpsFrames(0)
{
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);

    m_shaders.add("lighting.vert", "lighting.frag");
    m_shaders.add("lighting_normal.vert", "lighting_normal.frag");
    m_envShaders.add("lighting.vert", "lighting_env.frag");
    m_envShaders.add("lighting_normal.vert", "lighting_normal_env.frag");

    glGenBuffers(1, &m_cameraUBO);
    glBindBuffer(GL_UNIFORM_BUFFER, m_cameraUBO);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(CameraUBO), NULL, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, m_cameraUBO);

    glGenBuffers(1, &m_sceneUBO);
    glBindBuffer(GL_UNIFORM_BUFFER, m_sceneUBO);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(SceneUBO), NULL, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, 1, m_sceneUBO);

    glGenBuffers(1, &m_environmentUBO);
    glBindBuffer(GL_UNIFORM_BUFFER, m_environmentUBO);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(EnvironmentUBO), NULL, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, 4, m_environmentUBO);

    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    // A model that fails to load at startup is fatal, with the loader's full error
#if defined(__EMSCRIPTEN__)
    std::string path("assets/teapot.glb");
#else
    std::string path(getModel(argc, argv));
#endif

    // Match the old cubemaps.cc sample :)
    if (path == "assets/teapot.glb") {
        swapSkybox();
        m_reflections = true;
    }

    Panel *panel = m_gui.root().add<Panel>();
    panel->setPosition(10, 10);
    m_modelLabel = panel->add<Label>();
    m_fpsLabel = panel->add<Label>("FPS: -");
    m_cameraLabel = panel->add<Label>();

    CheckBox *rotate = panel->add<CheckBox>("Rotate", m_autoRotate);
    rotate->onToggled = [this](bool checked) { m_autoRotate = checked; };

    CheckBox *skybox = panel->add<CheckBox>("Skybox", m_showSkybox);
    skybox->onToggled = [this](bool checked) { m_showSkybox = checked; };

    CheckBox *reflections = panel->add<CheckBox>("Reflections", m_reflections);
    reflections->onToggled = [this](bool checked) { m_reflections = checked; };

    Button *reset = panel->add<Button>("Reset camera");
    reset->onClicked = [this]() { frameCamera(); };

    if (SampleBrowser::available()) {
        Button *select = panel->add<Button>("Select sample");
        select->onClicked = [this]() { m_browser->open(m_modelPath); };
        // Added after the panel, so the dialog's overlay is on top of it
        m_browser = std::make_unique<SampleBrowser>(m_gui, [this](const std::string &path) { return loadModel(path); });
        m_browser->resize(fbSize());
    }

    // Opened with B. Also added after the panel, to be on top of it
    m_shapeMenu = std::make_unique<ShapeMenu>(m_gui, [this](const ShapeChoice &choice) { showShape(choice); },
                                              [this]() { showGltf(); });

    setModel(std::make_unique<Himmeli>(path), path);
    setFreeCamera(false);
}

std::string GltfViewES3::loadModel(const std::string &path)
{
    try {
        setModel(std::make_unique<Himmeli>(path), path);
        return {};
    } catch (const std::exception &e) {
        return e.what();
    }
}

void GltfViewES3::setModel(std::unique_ptr<Himmeli> model, const std::string &path)
{
    m_gltf = std::move(model);
    m_modelPath = path;
    showGltf();
}

void GltfViewES3::showGltf()
{
    m_shape.reset();
    show(*m_gltf, std::filesystem::path(m_modelPath).filename().string(), false);
}

void GltfViewES3::showShape(const ShapeChoice &choice)
{
    m_shape = choice.make();
    show(*m_shape, choice.name, true);
}

void GltfViewES3::show(Node &node, const std::string &name, bool fromAbove)
{
    m_model = &node;
    m_viewFromAbove = fromAbove;
    m_modelLabel->setText(name);

    Bounds bounds = m_model->bounds();
    m_modelCenter = bounds.valid ? (bounds.min + bounds.max) * 0.5f : glm::vec3(0.0f);
    m_modelRadius = bounds.valid ? glm::length(bounds.max - bounds.min) * 0.5f : 1.0f;
    if (!(m_modelRadius > 1e-6f) || !std::isfinite(m_modelRadius))
        m_modelRadius = 1.0f;

    m_rotationAngle = 0.0f;
    frameCamera();
}

void GltfViewES3::frameCamera()
{
    m_orbit.frame(m_modelCenter, m_modelRadius);
    if (m_viewFromAbove)
        m_orbit.data.pitch = shapeViewPitch;
    if (m_freeMode)
        syncFreeCamera();
}

// Puts the free camera where the orbit camera is, looking the same way, scaled to the model
void GltfViewES3::syncFreeCamera()
{
    m_orbit.iterate();
    m_freeCam.data.position = m_orbit.data.position;
    m_freeCam.data.yaw = m_orbit.data.yaw + 180.0f;
    m_freeCam.data.pitch = -m_orbit.data.pitch;
    m_freeCam.data.fov = m_orbit.data.fov;
    m_freeCam.data.nearPlane = m_orbit.data.nearPlane;
    m_freeCam.data.farPlane = m_orbit.data.farPlane;
    // Cross the model in about 1.5 seconds (speed is in units per millisecond)
    m_freeCam.data.speed = 2.0f * m_modelRadius / 1500.0f;
}

void GltfViewES3::setFreeCamera(bool free)
{
    if (free && !m_freeMode)
        syncFreeCamera();
    m_freeMode = free;
    m_cameraLabel->setText(free ? "Camera: Free" : "Camera: Orbit");
}

void GltfViewES3::swapSkybox()
{
    if (m_skybox == &m_hdriSky) {
        if (!m_cubemapSky)
            m_cubemapSky = std::make_unique<Skybox>(cubemapSkyImages);
        m_skybox = m_cubemapSky.get();
    } else {
        m_skybox = &m_hdriSky;
    }
}

bool GltfViewES3::dialogOpen() const
{
    return (m_browser && m_browser->isOpen()) || m_shapeMenu->isOpen();
}

SDL_AppResult GltfViewES3::event(SDL_Event *event)
{
    if (m_gui.event(event))
        return SDL_APP_CONTINUE;

    if (event->type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED && event->window.windowID == windowId() && m_browser)
        m_browser->resize(fbSize());

    if (!dialogOpen()) {
        if (event->type == SDL_EVENT_KEY_UP && event->key.scancode == SDL_SCANCODE_C)
            setFreeCamera(!m_freeMode);
        if (event->type == SDL_EVENT_KEY_UP && event->key.scancode == SDL_SCANCODE_B)
            m_shapeMenu->open(std::filesystem::path(m_modelPath).filename().string());
        if (event->type == SDL_EVENT_KEY_UP && event->key.scancode == SDL_SCANCODE_V)
            swapSkybox();

        if (m_freeMode)
            m_freeCam.event(event);
        else
            m_orbit.event(event);
    }

    return EsMylly::event(event);
}

SDL_AppResult GltfViewES3::iterate()
{
    if (m_freeMode)
        m_freeCam.iterate(!dialogOpen());
    else
        m_orbit.iterate();

    const glm::mat4 &view = m_freeMode ? m_freeCam.view() : m_orbit.view();
    const glm::mat4 &projection = m_freeMode ? m_freeCam.projection() : m_orbit.projection();
    glm::vec3 viewPos = m_freeMode ? m_freeCam.data.position : m_orbit.data.position;

    CameraUBO cameraData {
        .view = view,
        .projection = projection
    };
    glBindBuffer(GL_UNIFORM_BUFFER, m_cameraUBO);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(cameraData), &cameraData);

    SceneUBO sceneData {
        .lightPos = glm::vec4(m_modelCenter + lightOffset * m_modelRadius, 0.0f),
        .viewPos = glm::vec4(viewPos, 0.0f)
    };
    glBindBuffer(GL_UNIFORM_BUFFER, m_sceneUBO);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(sceneData), &sceneData);

    if (m_reflections) {
        EnvironmentUBO envData {
            .strength = reflectionStrength
        };
        glBindBuffer(GL_UNIFORM_BUFFER, m_environmentUBO);
        glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(envData), &envData);

        m_skybox->activate(2);
    }

    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    uint64_t now = SDL_GetTicks();
    uint64_t deltaTicks = m_lastFrameTicks ? now - m_lastFrameTicks : 0;
    m_lastFrameTicks = now;

    ++m_fpsFrames;
    if (!m_fpsWindowStart)
        m_fpsWindowStart = now;
    if (now - m_fpsWindowStart >= 500) {
        char fps[32];
        snprintf(fps, sizeof(fps), "FPS: %.0f",
                 static_cast<double>(m_fpsFrames) * 1000.0 / static_cast<double>(now - m_fpsWindowStart));
        m_fpsLabel->setText(fps);
        m_fpsWindowStart = now;
        m_fpsFrames = 0;
    }

    if (m_autoRotate && (m_freeMode || !m_orbit.isMoving()))
        m_rotationAngle += glm::radians(static_cast<float>(deltaTicks) / 50.0f);

    // Spin about the model's own center: R(x - c) + c, written as T * R with T = c - R c
    glm::mat4 spin = glm::rotate(glm::mat4(1.0f), m_rotationAngle, up);
    m_model->rotate(glm::mat4(1.0f), m_rotationAngle, up);
    m_model->translate(glm::mat4(1.0f), m_modelCenter - glm::vec3(spin * glm::vec4(m_modelCenter, 1.0f)));

    glClearColor(0.0f, 0.0f, 0.5f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    m_model->draw(m_reflections ? m_envShaders : m_shaders);

    // Draw after the model, so the sky only shades the pixels the model left uncovered
    if (m_showSkybox)
        m_skybox->draw(view, projection);

    m_gui.draw();

    return EsMylly::iterate();
}

ESMYLLY_MAIN_IMPLEMENTATION(GltfViewES3)
