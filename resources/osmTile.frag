#version 410 core

uniform sampler2D tex0;
uniform int uColorMode;    // 0 = Inverted Dark Greyscale, 1 = Natural Colour
uniform float uBrightness; // 0.1 .. 1.0

in vec2 vTexCoord;

out vec4 fragColor;

void main()
{
    vec4 texelColor = texture(tex0, vTexCoord);
    vec3 rgb = texelColor.rgb;

    if (uColorMode == 0) {
        float luminance = dot(rgb, vec3(0.3, 0.59, 0.11));
        luminance = 1.0 - luminance;
        rgb = vec3(luminance);
    }

    rgb *= uBrightness;
    fragColor = vec4(rgb, texelColor.a);
}
