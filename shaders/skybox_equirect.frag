#version 300 es
precision highp float;

in vec3 TexCoord;

uniform highp sampler2D equirect;
uniform float exposure;

out vec4 FragColor;

const float PI = 3.14159265359;

void main()
{
    vec3 dir = normalize(TexCoord);
    // The image's center faces -Z and u grows to the right; the texture is loaded flipped, so v = 1 is up
    vec2 uv = vec2(atan(dir.x, -dir.z) / (2.0 * PI) + 0.5,
                   asin(clamp(dir.y, -1.0, 1.0)) / PI + 0.5);
    // An explicit level: the texture has no mipmaps, and implicit derivatives would jump where u wraps
    vec3 color = textureLod(equirect, uv, 0.0).rgb * exposure;

    // Reinhard tone mapping, then gamma encoding, since the framebuffer isn't sRGB and the lit models are
    // shaded straight from their 8-bit textures
    color = color / (1.0 + color);
    FragColor = vec4(pow(color, vec3(1.0 / 2.2)), 1.0);
}
