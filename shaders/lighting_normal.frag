#version 300 es
precision highp float;

in vec3 FragPos;
in vec3 Normal;
in vec2 TexCoord;
in vec4 Tangent;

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

layout (std140) uniform Scene_1 {
    SceneData scene;
};

layout (std140) uniform Material_3 {
    MaterialData mat;
};

uniform sampler2D color_0;
uniform sampler2D normal_1;

out vec4 FragColor;

void main()
{
    vec3 color = vec3(texture(color_0, TexCoord)) * mat.colorFactor.rgb;
    vec3 ambient = 0.15 * color;

    vec3 N = normalize(Normal);
    vec3 T = normalize(Tangent.xyz - N * dot(N, Tangent.xyz));
    vec3 B = cross(N, T) * Tangent.w;
    vec3 tangentNormal = vec3(texture(normal_1, TexCoord)) * 2.0 - 1.0;
    tangentNormal.xy *= mat.normalScale;
    vec3 normal = normalize(mat3(T, B, N) * tangentNormal);

    vec3 lightDir = normalize(scene.lightPos.xyz - FragPos);
    float diff = max(dot(normal, lightDir), 0.0);
    vec3 diffuse = diff * color;

    vec3 viewDir = normalize(scene.viewPos.xyz - FragPos);
    vec3 halfDir = normalize(lightDir + viewDir);
    float spec = pow(max(dot(normal, halfDir), 0.0), mat.shininess);
    vec3 specular = vec3(0.3) * spec;

    FragColor = vec4(ambient + diffuse + specular, 1.0);
}
