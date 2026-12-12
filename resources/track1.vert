#version 410 core

layout(location = 0) in vec3 position;
layout(location = 1) in vec4 aPointData; // rgb = vertex colour, a = max raw step metres entering this point

uniform mat4 mvp;

out float vTime;
out vec4 vPointData;

void main()
{
    gl_Position = mvp * vec4(position.xy, 0.0, 1.0);
    vTime = position.z;
    vPointData = aPointData;
}
