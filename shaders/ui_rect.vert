#version 300 es

layout (location = 0) in vec2 inPosition;

uniform mat4 projection;
uniform vec4 rect;

// Position within the rect in pixels, from its top-left corner
out vec2 Local;

void main()
{
    Local = inPosition * rect.zw;
    gl_Position = projection * vec4(rect.xy + Local, 0.0, 1.0);
}
