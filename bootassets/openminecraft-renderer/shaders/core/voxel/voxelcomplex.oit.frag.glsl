#version 330 core
#extension GL_ARB_separate_shader_objects : enable

layout(location = 0) in vec2 voxTexCoord;
layout(location = 2) in float voxTexLayer;
layout(location = 3) in float voxAoLevel;
layout(location = 4) in vec2 voxLight;
layout(location = 5) in float voxFactor;
layout(location = 6) flat in int voxSecondaryTex;
layout(location = 7) flat in vec3 voxColormap;

layout(location = 0) out vec4 outColor;
layout(location = 1) out vec4 outReveal;

#include "basics/fog.glsl"
#include "basics/depthweight.glsl"
#include "basics/structs/camera.glsl"
uniform sampler2DArray inTexture;
uniform sampler2DArray inTextureSec;
uniform samplerBuffer inChunkPos;
#include "basics/structs/fog.glsl"
uniform sampler2D inLightmap;

void main()
{
    float unused2 = texelFetch(inChunkPos, 0).r;

    float ao = mix(1.0, 0.2, voxAoLevel / 3.0);

    vec4 texColor;
    if (voxSecondaryTex == 0)
    {
        texColor = texture(inTexture, vec3(voxTexCoord, voxTexLayer));
    }
    else
    {
        texColor = texture(inTextureSec, vec3(voxTexCoord, voxTexLayer));
    }

    if (texColor.a < 0.005)
    {
        discard;
    }
    vec3 result = voxFactor * ao * texColor.rgb * voxColormap;

    outReveal = vec4(texColor.a);
    float depthWeight = depthweight_weight();
    vec3 fogged = fog_gen_rgb(result.rgb * texture(inLightmap, voxLight).rgb, fog.fogStart, fog.fogEnd,
                              vec3(fog.fogR, fog.fogG, fog.fogB));
    float alphaWeight = texColor.a * depthWeight;
    outColor = vec4(fogged * texColor.a * depthWeight, alphaWeight);
}
