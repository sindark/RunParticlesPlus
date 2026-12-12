#version 410 core

uniform vec4 uColor;
uniform int  uUsePointColor;

in vec2 gsTexCoord;
in vec3 gsColor;

out vec4 fragColor;

void main(void)
{
    float yVal = 0.5;
    vec4 baseColor = (uUsePointColor == 1) ? vec4(gsColor, uColor.a) : uColor;
    fragColor = baseColor * yVal;
}
