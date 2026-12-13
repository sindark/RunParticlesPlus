#version 410 core

uniform vec4  uColor;
uniform int   uUsePointColor;
uniform float uLineAlpha;

in vec2 gsTexCoord;
in vec3 gsColor;

out vec4 fragColor;

void main(void)
{
    float alpha = 0.5;
    if (uLineAlpha > 0.0) {
        alpha = uLineAlpha;
    }
    vec4 baseColor = uColor;
    if (uUsePointColor == 1) {
        baseColor = vec4(gsColor, uColor.a);
    }
    fragColor = baseColor * alpha;
}
