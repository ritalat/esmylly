#version 300 es
precision highp float;

in vec3 FragPos;
in vec3 Normal;
in vec2 TexCoord;

struct SceneData {
    vec4 lightPos;
    vec4 viewPos;
};

struct MaterialData {
    vec4 colorFactor;
    float normalScale;
    float shininess;
    float pad0;
    float pad1;
};

struct EnvironmentData {
    float strength;
    float pad0;
    float pad1;
    float pad2;
};

layout (std140) uniform Scene_1 {
    SceneData scene;
};

layout (std140) uniform Material_3 {
    MaterialData mat;
};

layout (std140) uniform Environment_4 {
    EnvironmentData env;
};

uniform sampler2D color_0;
uniform samplerCube cube_2;

out vec4 FragColor;

void main()
{
    vec3 color = vec3(texture(color_0, TexCoord)) * mat.colorFactor.rgb;
    vec3 ambient = 0.15 * color;

    vec3 normal = normalize(Normal);
    vec3 lightDir = normalize(scene.lightPos.xyz - FragPos);
    float diff = max(dot(normal, lightDir), 0.0);
    vec3 diffuse = diff * color;

    vec3 viewDir = normalize(scene.viewPos.xyz - FragPos);
    vec3 halfDir = normalize(lightDir + viewDir);
    float spec = pow(max(dot(normal, halfDir), 0.0), mat.shininess);
    vec3 specular = vec3(0.3) * spec;

    vec3 phong = ambient + diffuse + specular;

    // Same z flip as skybox.frag, so reflections match the visible sky
    vec3 dir = reflect(-viewDir, normal);
    phong = mix(phong, texture(cube_2, vec3(dir.xy, -dir.z)).rgb, env.strength);

    FragColor = vec4(phong, 1.0);
}
