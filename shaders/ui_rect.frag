#version 300 es
precision highp float;

in vec2 Local;

uniform vec4 rect;
uniform vec4 fillColor;
uniform vec4 borderColor;
uniform float borderWidth;

out vec4 FragColor;

void main()
{
    // Fragment centers sit at half-pixel offsets, so for an integer-aligned rect this selects exactly the
    // outermost borderWidth rows and columns of pixels
    bool onBorder = Local.x < borderWidth || Local.y < borderWidth ||
                    Local.x > rect.z - borderWidth || Local.y > rect.w - borderWidth;
    vec4 border = onBorder ? borderColor : vec4(0.0);

    // Border composited over the fill, so one pass blends onto the scene exactly like drawing the fill and
    // then the border on top of it
    float alpha = border.a + fillColor.a * (1.0 - border.a);
    if (alpha <= 0.0)
        discard;
    vec3 premultiplied = border.rgb * border.a + fillColor.rgb * fillColor.a * (1.0 - border.a);
    FragColor = vec4(premultiplied / max(alpha, 1e-6), alpha);
}
