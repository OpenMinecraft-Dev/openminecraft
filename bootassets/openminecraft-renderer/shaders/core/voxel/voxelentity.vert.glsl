#version 330 core
#extension GL_ARB_separate_shader_objects : enable

#vertex

#include "basics/vertexgen.glsl"

layout(location = 0) out vec2 voxTexCoord;

#include "basics/structs/camera.glsl"
uniform samplerBuffer inEntityMetadata;
uniform sampler2D inTexture;

void main()
{
    gl_Position = camera.viewProj * (vec4(vertexgen_cube() + texelFetch(inEntityMetadata, entityId).xyz, 1.0));
    voxTexCoord = vertexgen_cubeuv();
}