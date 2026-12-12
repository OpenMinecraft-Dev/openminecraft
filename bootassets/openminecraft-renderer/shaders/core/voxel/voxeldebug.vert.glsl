#version 330 core
#extension GL_ARB_separate_shader_objects : enable

#vertex

#include "basics/vertexgen.glsl"
#include "basics/structs/camera.glsl"

uniform DebugData
{
    vec2 viewport;
    float lineWidth;
    float padding;
}
debug;

void main()
{
    vec4 clipA = camera.viewProj * vec4(voxelPos.xyz, 1.0);
    vec4 clipB = camera.viewProj * vec4(voxelOther.xyz, 1.0);

    vec2 ndcA = clipA.xy / clipA.w;
    vec2 ndcB = clipB.xy / clipB.w;
    vec2 dir = (ndcB - ndcA) * debug.viewport;
    if (length(dir) < 1e-6)
    {
        dir = vec2(1.0, 0.0);
    }
    vec2 normal = normalize(vec2(-dir.y, dir.x));

    float endpoint = voxelOther.w;
    vec4 clip = endpoint > 0.5 ? clipB : clipA;
    vec2 offset = normal * (debug.lineWidth / debug.viewport);
    clip.xy += offset * clip.w * voxelPos.w;
    gl_Position = clip;
}
