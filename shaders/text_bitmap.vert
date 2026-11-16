#version 300 es

layout (location = 0) in vec2 inPosition;
layout (location = 1) in vec2 inTexCoord;

uniform mat4 projection;
uniform mat2 texScale;
uniform vec2 offset;
uniform float scale;

out vec2 TexCoord;

void main()
{
    TexCoord = texScale * inTexCoord;
    gl_Position = projection * vec4(offset + scale * inPosition, 0.0, 1.0);
}
