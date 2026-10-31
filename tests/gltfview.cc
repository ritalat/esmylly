#include "camera_orbit.hh"
#include "gllelu.hh"
#include "gllelu_main.hh"
#include "himmeli.hh"
#include "model.hh"
#include "shader_set.hh"

#include "glad/gles2.h"
#include "glm/glm.hpp"
#include "glm/gtc/matrix_transform.hpp"
#include "SDL3/SDL.h"

#include <cstdint>
#include <string_view>

const char *defaultModel = "gltf-samples/Models/Duck/glTF/Duck.gltf";
auto getModel = [](int argc, char *argv[]) -> std::string_view {
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]).substr(0, 2) != "--")
            return argv[i];
    }
    return defaultModel;
};

const glm::vec3 lightPos(2.0f, 3.0f, 3.0f);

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

class GltfViewES3: public GLlelu
{
public:
    GltfViewES3(int argc, char *argv[]);
    virtual ~GltfViewES3();
    virtual SDL_AppResult event(SDL_Event *event);
    virtual SDL_AppResult iterate();

private:
    CameraOrbit m_camera;
    ShaderSet m_shaders;
    Himmeli m_gltfModel;
    unsigned int m_cameraUBO;
    unsigned int m_sceneUBO;
    float m_rotationAngle;
    uint64_t m_lastFrameTicks;
};

GltfViewES3::GltfViewES3(int argc, char *argv[]):
    GLlelu(argc, argv),
    m_camera(this),
    m_gltfModel(getModel(argc, argv)),
    m_cameraUBO(0),
    m_sceneUBO(0),
    m_rotationAngle(0.0f),
    m_lastFrameTicks(0)
{
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);

    m_shaders.add("lighting.vert", "lighting.frag");
    m_shaders.add("lighting_normal.vert", "lighting_normal.frag");

    glGenBuffers(1, &m_cameraUBO);
    glBindBuffer(GL_UNIFORM_BUFFER, m_cameraUBO);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(CameraUBO), NULL, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, m_cameraUBO);

    glGenBuffers(1, &m_sceneUBO);
    glBindBuffer(GL_UNIFORM_BUFFER, m_sceneUBO);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(SceneUBO), NULL, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, 1, m_sceneUBO);

    glBindBuffer(GL_UNIFORM_BUFFER, 0);
}

GltfViewES3::~GltfViewES3()
{
}

SDL_AppResult GltfViewES3::event(SDL_Event *event)
{
    m_camera.event(event);
    return GLlelu::event(event);
}

SDL_AppResult GltfViewES3::iterate()
{
    m_camera.iterate();

    glClearColor(0.0f, 0.0f, 0.5f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);


    CameraUBO cameraData {
        .view = m_camera.view(),
        .projection = m_camera.projection()
    };
    glBindBuffer(GL_UNIFORM_BUFFER, m_cameraUBO);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(cameraData), &cameraData);

    SceneUBO sceneData {
        .lightPos = glm::vec4(lightPos, 0.0f),
        .viewPos = glm::vec4(m_camera.data.position, 0.0f)
    };
    glBindBuffer(GL_UNIFORM_BUFFER, m_sceneUBO);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(sceneData), &sceneData);

    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    uint64_t now = SDL_GetTicks();
    uint64_t deltaTicks = m_lastFrameTicks ? now - m_lastFrameTicks : 0;
    m_lastFrameTicks = now;

    if (!m_camera.isMoving())
        m_rotationAngle += glm::radians(static_cast<float>(deltaTicks) / 50.0f);

    m_gltfModel.rotate(glm::mat4(1.0f), m_rotationAngle, glm::vec3(0.0f, 1.0f, 0.0f));

    m_gltfModel.draw(m_shaders);

    return GLlelu::iterate();
}

GLLELU_MAIN_IMPLEMENTATION(GltfViewES3)
