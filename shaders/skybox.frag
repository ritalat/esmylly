#version 300 es
precision highp float;

in vec3 TexCoord;

uniform samplerCube skybox;

out vec4 FragColor;

void main()
{
    // Cubemaps are left-handed: looked up with plain world directions, the faces would show mirrored. Flipping z
    // fixes that and puts the front face at -Z, like the center of skybox_equirect.frag's image
    FragColor = vec4(texture(skybox, vec3(TexCoord.xy, -TexCoord.z)).rgb, 1.0);
}
