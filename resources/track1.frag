#version 410 core

uniform vec4  uColor;
uniform int   uUsePointColor;
uniform float uLineAlpha;

in vec2 gsTexCoord;
in vec3 gsColor;

out vec4 fragColor;

void main(void)
{
    float alpha = (uLineAlpha > 0.0) ? uLineAlpha : 0.5;
    vec4 baseColor = (uUsePointColor == 1) ? vec4(gsColor, uColor.a) : uColor;
    fragColor = baseColor * alpha;
}
