precision highp float;

#ifdef VERTEX_SHADER
#include "basics/geometry.glsl"
#include "basics/texelbuf.glsl"
#include "basics/vertexgen.glsl"
#include "basics/omfg/omfg.glsl"

#vertex

uniform ScreenData
{
    float width;
    float height;
}
ubo;
uniform samplerBuffer GlyphData;

layout(location = 0) out vec2 glyphUv;
layout(location = 1) flat out vec4 glyphBbox;
layout(location = 2) flat out float glyphFactor;
layout(location = 3) flat out int glyphId;
layout(location = 4) flat out uint glyphObjectTableOffset;
layout(location = 5) flat out int glyphCommandEnd;
layout(location = 6) flat out vec4 glyphColor;

void main()
{
    vec2 inPosition = (vertexgen_quad_normal() - 0.5) * 1.5 + 0.5;
    vec2 glyphCenter = inGlyphPos.xy + inGlyphPos.zw * 0.5;
    vec2 glyphSize = abs(inGlyphPos.zw) * inGlyphScale;
    vec2 screenPos = glyphCenter + (inPosition - 0.5) * glyphSize;

    gl_Position = vec4(geom_toNdc(screenPos, ubo.width, ubo.height), geom_zOrderDepth(inGlyphDepth), 1.0);

    OMFGMetadata metadata = omfg_parseMetadata(GlyphData, inGlyphId);
    glyphUv = vec2(inPosition.x, 1 - inPosition.y);
    glyphBbox = metadata.bbox;
    glyphFactor = inGlyphFactor;
    glyphId = inGlyphId;
    glyphObjectTableOffset = metadata.objectTableOffset;
    glyphCommandEnd = omfg_commandEnd(metadata);
    glyphColor = inGlyphColor;
}
#endif

#ifdef FRAGMENT_SHADER
#include "basics/omfg/omfg.glsl"
#include "basics/omfg/omfg_outline.glsl"

layout(location = 0) in vec2 glyphUv;
layout(location = 1) flat in vec4 glyphBbox;
layout(location = 2) flat in float glyphFactor;
layout(location = 3) flat in int glyphId;
layout(location = 4) flat in uint glyphObjectTableOffset;
layout(location = 5) flat in int glyphCommandEnd;
layout(location = 6) flat in vec4 glyphColor;

layout(location = 0) out vec4 outColor;

uniform ScreenData
{
    float width;
    float height;
}
ubo;
uniform samplerBuffer GlyphData;

void main()
{
    float unused = ubo.width;

    float bboxMargin = max(glyphFactor * 2.0, 1e-4);
    if (glyphUv.x < glyphBbox.x - bboxMargin || glyphUv.x > glyphBbox.y + bboxMargin ||
        glyphUv.y < glyphBbox.z - bboxMargin || glyphUv.y > glyphBbox.w + bboxMargin)
    {
        discard;
    }

    vec4 final = vec4(0.0);

    int cmdoffset = omfg_commandStart(glyphId);
    while (cmdoffset != 0xffffffff)
    {
        OMFGCommand cmd;
        cmdoffset = int(omfg_iterateCommand(GlyphData, cmdoffset, int(glyphCommandEnd), cmd));

        mat3 invTransform = omfg_parseTransform(GlyphData, cmd.transformOffset);
        vec2 uv = omfg_applyInverse(invTransform, glyphUv);

        if (cmd.type == 0u)
        {
            uint outlineoff = omfg_parseObjectOffset(GlyphData, glyphId, glyphObjectTableOffset,
                                                     omfg_parseCmdArgi(GlyphData, cmd, 0));
            OMFGOutlineHeader outh = omfg_parseOutline(GlyphData, int(outlineoff));
            vec4 raw = omfg_resolveColor(uint(omfg_parseCmdArgi(GlyphData, cmd, 1)),
                                         uint(omfg_parseCmdArgi(GlyphData, cmd, 2)), glyphColor);
            raw.x = pow(raw.x, 2.2);
            raw.y = pow(raw.y, 2.2);
            raw.z = pow(raw.z, 2.2);
            raw.w = pow(raw.w, 2.2);
            vec4 clr =
                raw * vec4(vec3(1.0), smoothstep(-glyphFactor, glyphFactor, omfg_glyphDistance(GlyphData, outh, uv)));
            vec4 src = vec4(clr.rgb * clr.a, clr.a);
            final = src + final * (1.0 - src.a);
        }
    }

    outColor = final;
}
#endif
