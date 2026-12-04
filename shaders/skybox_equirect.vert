#version 300 es

uniform mat3 faceAxes;

out vec3 TexCoord;

void main()
{
    // Down is towards positive y here: a cubemap face starts from the top row of its image, a framebuffer from its
    // bottom row
    vec2 pos = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);
    TexCoord = faceAxes * vec3(pos, 1.0);
    gl_Position = vec4(pos, 0.0, 1.0);
}
