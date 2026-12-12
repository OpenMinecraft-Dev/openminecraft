#version 330 core
#extension GL_ARB_separate_shader_objects : enable

#vertex

#include "basics/vertexgen.glsl"

#include "basics/structs/camera.glsl"
uniform samplerBuffer inEntityMetadata;
uniform sampler2D inTexture;

void main()
{
    gl_Position = camera.viewProj * (vec4(vertexgen_cube() + texelFetch(inEntityMetadata, entityId).xyz, 1.0));
    float t = gl_Position.w;
    gl_Position.w = texture(inTexture, vec2(0.0)).r;
    gl_Position.w = t;
}