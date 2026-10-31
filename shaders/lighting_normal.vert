#version 300 es

layout (location = 0) in vec3 inPosition;
layout (location = 1) in vec3 inNormal;
layout (location = 2) in vec2 inTexCoord;
layout (location = 3) in vec4 inTangent;

struct CameraData {
    mat4 view;
    mat4 projection;
};

struct ModelData {
    mat4 model;
    mat4 normalMat;
};

layout(std140) uniform Camera_0 {
    CameraData cam;
};

layout(std140) uniform Model_2 {
    ModelData model;
};

out vec3 FragPos;
out vec3 Normal;
out vec2 TexCoord;
out vec4 Tangent;

void main()
{
    vec4 worldPos = model.model * vec4(inPosition, 1.0);
    FragPos = vec3(worldPos);
    Normal = mat3(model.normalMat) * inNormal;
    TexCoord = inTexCoord;
    Tangent = vec4(mat3(model.model) * inTangent.xyz, inTangent.w);
    gl_Position = cam.projection * cam.view * worldPos;
}
