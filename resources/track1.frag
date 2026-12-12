#version 410 core

uniform float THICKNESS;
uniform float MITER_LIMIT;
uniform vec2  WIN_SCALE;
uniform float TIME_SECONDS;
uniform int   uGapFilterEnabled;
uniform float uGapThresholdMeters;

layout(lines_adjacency) in;
layout(triangle_strip, max_vertices = 7) out;

in float vTime[];
in vec4 vPointData[];

out vec2 gsTexCoord;
out vec3 gsColor;

vec2 screen_space(vec4 vertex)
{
    return vec2(vertex.xy / vertex.w) * WIN_SCALE;
}

void main(void)
{
    if (vTime[1] >= TIME_SECONDS) {
        return;
    }

    // Filter out GPS jumps (using raw GPS step distance so zoomed-out straight roads stay intact)
    if (uGapFilterEnabled == 1 && vPointData[2].a > uGapThresholdMeters) {
        return;
    }

    vec2 p0 = screen_space(gl_in[0].gl_Position);
    vec2 p1 = screen_space(gl_in[1].gl_Position);
    vec2 p2 = screen_space(gl_in[2].gl_Position);
    vec2 p3 = screen_space(gl_in[3].gl_Position);

    bool isActiveTip = (vTime[2] > TIME_SECONDS);
    float segDt = vTime[2] - vTime[1];
    float segFrac = isActiveTip
        ? ((segDt > 1e-5) ? clamp((TIME_SECONDS - vTime[1]) / segDt, 0.0, 1.0) : 1.0)
        : 1.0;

    vec2 p2Draw = isActiveTip ? mix(p1, p2, segFrac) : p2;
    vec3 c2Draw = isActiveTip ? mix(vPointData[1].rgb, vPointData[2].rgb, segFrac) : vPointData[2].rgb;

    vec2 seg = p2Draw - p1;
    if (dot(seg, seg) < 1e-6) {
        return;
    }
    vec2 v1 = normalize(seg);

    vec2 area = WIN_SCALE * 1.2;
    if (p1.x < -area.x || p1.x > area.x) return;
    if (p1.y < -area.y || p1.y > area.y) return;
    if (p2Draw.x < -area.x || p2Draw.x > area.x) return;
    if (p2Draw.y < -area.y || p2Draw.y > area.y) return;

    bool prevIsGap = (uGapFilterEnabled == 1 && vPointData[1].a > uGapThresholdMeters) ||
                     (dot(p1 - p0, p1 - p0) < 1e-6);
    bool nextIsGap = isActiveTip ||
                     (uGapFilterEnabled == 1 && vPointData[3].a > uGapThresholdMeters) ||
                     (dot(p3 - p2, p3 - p2) < 1e-6);

    vec2 v0 = prevIsGap ? v1 : normalize(p1 - p0);
    vec2 v2 = nextIsGap ? v1 : normalize(p3 - p2);

    vec2 n0 = vec2(-v0.y, v0.x);
    vec2 n1 = vec2(-v1.y, v1.x);
    vec2 n2 = vec2(-v2.y, v2.x);

    vec2 miter_a = normalize(n0 + n1);
    vec2 miter_b = normalize(n1 + n2);

    float denom_a = dot(miter_a, n1);
    float denom_b = dot(miter_b, n1);
    float length_a = (abs(denom_a) > 1e-4) ? (THICKNESS / denom_a) : THICKNESS;
    float length_b = (abs(denom_b) > 1e-4) ? (THICKNESS / denom_b) : THICKNESS;

    if (dot(v0, v1) < -MITER_LIMIT) {
        miter_a = n1;
        length_a = THICKNESS;

        if (dot(v0, n1) > 0) {
            gsTexCoord = vec2(0, 0);
            gsColor = vPointData[1].rgb;
            gl_Position = vec4((p1 + THICKNESS * n0) / WIN_SCALE, 0.0, 1.0);
            EmitVertex();
            gsTexCoord = vec2(0, 0);
            gsColor = vPointData[1].rgb;
            gl_Position = vec4((p1 + THICKNESS * n1) / WIN_SCALE, 0.0, 1.0);
            EmitVertex();
            gsTexCoord = vec2(0, 0.5);
            gsColor = vPointData[1].rgb;
            gl_Position = vec4(p1 / WIN_SCALE, 0.0, 1.0);
            EmitVertex();
            EndPrimitive();
        } else {
            gsTexCoord = vec2(0, 1);
            gsColor = vPointData[1].rgb;
            gl_Position = vec4((p1 - THICKNESS * n1) / WIN_SCALE, 0.0, 1.0);
            EmitVertex();
            gsTexCoord = vec2(0, 1);
            gsColor = vPointData[1].rgb;
            gl_Position = vec4((p1 - THICKNESS * n0) / WIN_SCALE, 0.0, 1.0);
            EmitVertex();
            gsTexCoord = vec2(0, 0.5);
            gsColor = vPointData[1].rgb;
            gl_Position = vec4(p1 / WIN_SCALE, 0.0, 1.0);
            EmitVertex();
            EndPrimitive();
        }
    }

    if (dot(v1, v2) < -MITER_LIMIT) {
        miter_b = n1;
        length_b = THICKNESS;
    }

    gsTexCoord = vec2(0, 0);
    gsColor = vPointData[1].rgb;
    gl_Position = vec4((p1 + length_a * miter_a) / WIN_SCALE, 0.0, 1.0);
    EmitVertex();

    gsTexCoord = vec2(0, 1);
    gsColor = vPointData[1].rgb;
    gl_Position = vec4((p1 - length_a * miter_a) / WIN_SCALE, 0.0, 1.0);
    EmitVertex();

    gsTexCoord = vec2(0, 0);
    gsColor = c2Draw;
    gl_Position = vec4((p2Draw + length_b * miter_b) / WIN_SCALE, 0.0, 1.0);
    EmitVertex();

    gsTexCoord = vec2(0, 1);
    gsColor = c2Draw;
    gl_Position = vec4((p2Draw - length_b * miter_b) / WIN_SCALE, 0.0, 1.0);
    EmitVertex();

    EndPrimitive();
}
