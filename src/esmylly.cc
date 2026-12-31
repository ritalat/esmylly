#include "esmylly.hh"

#include "os_info.hh"
#include "path.hh"

#include "glad/gles2.h"
#include "SDL3/SDL.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
#if defined(__EMSCRIPTEN__)
#include <unistd.h>
#endif

#define WINDOW_WIDTH 1024
#define WINDOW_HEIGHT 768

#define WINDOW_NAME "SDL OpenGL"

namespace mly {

EsMylly::EsMylly(int argc, char *argv[], GLVersion glVersion):
    m_window(nullptr),
    m_context(nullptr),
    m_windowSize({ WINDOW_WIDTH, WINDOW_HEIGHT }),
    m_fullscreen(false),
    m_mouseGrab(false),
    m_windowedMouseGrab(false),
    m_headless(false),
    m_gamepad(nullptr)
{
    (void)glVersion;
#if defined(__EMSCRIPTEN__)
    dup2(1, 2);
#endif
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--headless")
            m_headless = true;
    }

    if (m_headless && !getenv("SDL_VIDEODRIVER"))
        SDL_SetHint("SDL_HINT_VIDEODRIVER", "offscreen");

    if (argc > 0) {
        Path exe = Path(argv[0]).filename();
        fprintf(stderr, "Starting %s (%s)\n", WINDOW_NAME, cpath(exe));
    } else {
        fprintf(stderr, "Starting %s\n", WINDOW_NAME);
    }

    char osInfo[256];
    getOsInfo(osInfo, sizeof(osInfo));
    fprintf(stderr, "OS: %s\n", osInfo);

    int linked = SDL_GetVersion();
    fprintf(stderr, "Compiled with: SDL %u.%u.%u\n",
                    SDL_MAJOR_VERSION, SDL_MINOR_VERSION, SDL_MICRO_VERSION);
    fprintf(stderr, "Loaded: SDL %u.%u.%u\n",
                    SDL_VERSIONNUM_MAJOR(linked),
                    SDL_VERSIONNUM_MINOR(linked),
                    SDL_VERSIONNUM_MICRO(linked));

    Path dataDir = datadir();
    if (dataDir.is_absolute()) {
        fprintf(stderr, "Data directory: %s\n", cpath(dataDir));
    } else {
        Path absolute = std::filesystem::weakly_canonical(dataDir);
        fprintf(stderr, "Data directory: %s (%s)\n", cpath(dataDir), cpath(absolute));
    }

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD))
        throw std::runtime_error("Failed to init SDL");

    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,
                        SDL_GL_CONTEXT_PROFILE_ES);
    m_window = SDL_CreateWindow(WINDOW_NAME,
                                WINDOW_WIDTH, WINDOW_HEIGHT,
                                SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    if (!m_window)
        throw std::runtime_error("Failed to create SDL window");

    m_context = SDL_GL_CreateContext(m_window);
    if (!m_context)
        throw std::runtime_error("Failed to create OpenGL context");

    if (!gladLoadGLES2((GLADloadfunc) SDL_GL_GetProcAddress))
        throw std::runtime_error("Failed to load OpenGL functions");

    SDL_GetWindowSizeInPixels(m_window, &m_fbSize.width, &m_fbSize.height);
    glViewport(0, 0, m_fbSize.width, m_fbSize.height);

    SDL_GL_SetSwapInterval(1);

    fprintf(stderr, "Window size: %dx%d\n", m_windowSize.width, m_windowSize.height);
    fprintf(stderr, "Drawable size: %dx%d\n", m_fbSize.width, m_fbSize.height);

    fprintf(stderr, "OpenGL vendor: %s\n", glGetString(GL_VENDOR));
    fprintf(stderr, "OpenGL renderer: %s\n", glGetString(GL_RENDERER));
    fprintf(stderr, "OpenGL version: %s\n", glGetString(GL_VERSION));
    fprintf(stderr, "OpenGL Shading Language version: %s\n",
                    glGetString(GL_SHADING_LANGUAGE_VERSION));

    if (!m_headless)
        SDL_ShowWindow(m_window);
}

EsMylly::~EsMylly()
{
    if (m_context)
        SDL_GL_DestroyContext(m_context);

    if (m_window)
        SDL_DestroyWindow(m_window);

    SDL_Quit();
}

SDL_AppResult EsMylly::event(SDL_Event *event)
{
    switch(event->type) {
        case SDL_EVENT_QUIT:
            return SDL_APP_SUCCESS;

        case SDL_EVENT_KEY_UP:
            if (SDL_SCANCODE_ESCAPE == event->key.scancode)
                return SDL_APP_SUCCESS;
            if (SDL_SCANCODE_F == event->key.scancode)
                windowFullscreen(!windowFullscreen());
            if (SDL_SCANCODE_G == event->key.scancode)
                windowGrab(!windowGrab());
            break;

        case SDL_EVENT_GAMEPAD_BUTTON_UP:
            if (m_gamepad && event->gbutton.which == m_gamepadId) {
                if (SDL_GAMEPAD_BUTTON_EAST == event->gbutton.button)
                return SDL_APP_SUCCESS;
                if (SDL_GAMEPAD_BUTTON_NORTH == event->gbutton.button)
                    windowFullscreen(!windowFullscreen());
            }
            break;

        case SDL_EVENT_GAMEPAD_ADDED:
            if (!m_gamepad) {
                m_gamepad = SDL_OpenGamepad(event->gdevice.which);
                m_gamepadId = SDL_GetJoystickID(SDL_GetGamepadJoystick(m_gamepad));
            }
            break;

        case SDL_EVENT_GAMEPAD_REMOVED:
            if (m_gamepad && event->cdevice.which == m_gamepadId) {
                SDL_CloseGamepad(m_gamepad);
                m_gamepad = NULL;
                m_gamepadId = 0;
                findGamepad();
            }
            break;

        case SDL_EVENT_WINDOW_RESIZED:
            if (event->window.windowID == windowId()) {
                updateWindowSize();
            }
            break;

        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            if (event->window.windowID == windowId()) {
                updateWindowSize();
            }
            break;

        default:
            break;
    }

    return SDL_APP_CONTINUE;
}

SDL_AppResult EsMylly::iterate()
{
    if (m_headless) {
        captureFrame("out.bmp");
        return SDL_APP_SUCCESS;
    }

    SDL_GL_SwapWindow(m_window);
    return SDL_APP_CONTINUE;
}

void EsMylly::windowName(std::string_view name)
{
    SDL_SetWindowTitle(m_window, name.data());
}

void EsMylly::windowSize(int w, int h)
{
    if (!m_fullscreen) {
        SDL_SetWindowSize(m_window, w, h);
    }
}

Size EsMylly::windowSize() const
{
    return m_windowSize;
}

Size EsMylly::fbSize() const
{
    return m_fbSize;
}

void EsMylly::updateWindowSize()
{
    SDL_GetWindowSize(m_window, &m_windowSize.width, &m_windowSize.height);
    SDL_GetWindowSizeInPixels(m_window, &m_fbSize.width, &m_fbSize.height);
    glViewport(0, 0, m_fbSize.width, m_fbSize.height);
}

void EsMylly::windowFullscreen(bool fullscreen)
{
    if (fullscreen != m_fullscreen) {
        if (fullscreen) {
            SDL_ShowWindow(m_window);
            m_windowedMouseGrab = m_mouseGrab;
            windowGrab(true);
        } else {
            windowGrab(m_windowedMouseGrab);
        }
    }
    m_fullscreen = fullscreen;
    SDL_SetWindowFullscreen(m_window, m_fullscreen);
}

bool EsMylly::windowFullscreen() const
{
    return m_fullscreen;
}

void EsMylly::windowGrab(bool grabMouse)
{
    m_mouseGrab = grabMouse;
    SDL_SetWindowRelativeMouseMode(m_window, m_mouseGrab);
}

bool EsMylly::windowGrab() const
{
    return m_mouseGrab;
}

unsigned int EsMylly::windowId() const
{
    return SDL_GetWindowID(m_window);
}

void EsMylly::findGamepad()
{
    int numJoysticks;
    SDL_JoystickID *joysticks = SDL_GetJoysticks(&numJoysticks);
    if (joysticks) {
        for (int i = 0; i < numJoysticks; ++i) {
            if (SDL_IsGamepad(i)) {
                m_gamepad = SDL_OpenGamepad(i);
                m_gamepadId = SDL_GetJoystickID(SDL_GetGamepadJoystick(m_gamepad));
                break;
            }
        }
        SDL_free(joysticks);
    }
}

SDL_Gamepad *EsMylly::gamepad() const
{
    return m_gamepad;
}

bool EsMylly::headless() const
{
    return m_headless;
}

void EsMylly::captureFrame(std::string_view path) const
{
    size_t rowBytes = static_cast<size_t>(m_fbSize.width) * 4;
    std::vector<unsigned char> pixels(rowBytes * static_cast<size_t>(m_fbSize.height));
    glReadPixels(0, 0, m_fbSize.width, m_fbSize.height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

    std::vector<unsigned char> flipped(pixels.size());
    for (int y = 0; y < m_fbSize.height; ++y)
        memcpy(flipped.data() + static_cast<size_t>(y) * rowBytes,
               pixels.data() + static_cast<size_t>(m_fbSize.height - 1 - y) * rowBytes, rowBytes);

    SDL_Surface *surface = SDL_CreateSurfaceFrom(m_fbSize.width, m_fbSize.height, SDL_PIXELFORMAT_RGBA32,
                                                 flipped.data(), static_cast<int>(rowBytes));

    if (!surface)
        throw std::runtime_error(std::string("Failed to create surface for frame capture: ") + SDL_GetError());

    bool ok = SDL_SaveBMP(surface, std::string(path).c_str());
    SDL_DestroySurface(surface);

    if (!ok)
        throw std::runtime_error(std::string("Failed to save captured frame: ") + SDL_GetError());
}

} // namespace mly
