#include "basics/omfg/omfg.glsl"
#include "basics/omfg/omfg_colorstops.glsl"
#include "basics/omfg/omfg_outline.glsl"
#include "basics/omfg/omfg_composite.glsl"
#include "basics/omfg/omfg_composite_stack.glsl"
#include "basics/sdf/sdf_ellipse.glsl"
#include "basics/sdf/sdf_rect.glsl"
#include "basics/geometry.glsl"
#include "basics/texelbuf.glsl"

#ifdef VERTEX_SHADER
#include "basics/vertexgen.glsl"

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
    glyphBbox = metadata.bbox;
    // OMFG outlines are stored in glyph-bbox coordinates, not in 0..1 quad UV.
    // Mapping the quad through the bbox (as textsdf.vert does) is required;
    // otherwise only a glyph whose bbox happens to cover most of 0..1 works
    // and every other glyph samples the wrong SDF region.
    glyphUv = metadata.bbox.xz + vec2(inPosition.x, 1 - inPosition.y) * (metadata.bbox.yw - metadata.bbox.xz);
    glyphFactor = inGlyphFactor;
    glyphId = inGlyphId;
    glyphObjectTableOffset = metadata.objectTableOffset;
    glyphCommandEnd = omfg_commandEnd(metadata, inGlyphId);
    glyphColor = inGlyphColor;
}
#endif

#ifdef FRAGMENT_SHADER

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

    OMFGCompositeStack st = omfg_stack_make();

    int cmdoffset = omfg_commandStart(glyphId);

    while (cmdoffset != 0xffffffff)
    {
        OMFGCommand cmd;
        cmdoffset = int(omfg_iterateCommand(GlyphData, cmdoffset, int(glyphCommandEnd), cmd));

        mat3 invTransform = omfg_parseTransform(GlyphData, glyphId, cmd.transformOffset);
        vec2 uv = omfg_applyInverse(invTransform, glyphUv);

        float clipSdf = 1e9;
        for (int i = 0; i < int(cmd.clipCount); ++i)
        {
            uint clipId;
            omfg_iterateClipId(GlyphData, cmd.clipBaseOffset, i, int(cmd.clipCount), clipId);
            uint clipOff = omfg_parseObjectOffset(GlyphData, glyphId, glyphObjectTableOffset, int(clipId));

            if (omfg_objectType(GlyphData, int(clipOff)) == 0)
            {
                OMFGOutlineHeader outh = omfg_parseOutline(GlyphData, int(clipOff));
                clipSdf = min(clipSdf, omfg_glyphDistance(GlyphData, outh, uv));
            }
            else
            {
                clipSdf = min(clipSdf, -sdf_rect_raw(uv, omfg_parseRect(GlyphData, int(clipOff))));
            }
        }

        vec4 src = vec4(0.0);
        if (cmd.type == 0u)
        {
            OMFGCommandArgFillGlyph args = omfg_parseCmdArgFillGlyph(GlyphData, cmd);
            uint outlineoff = omfg_parseObjectOffset(GlyphData, glyphId, glyphObjectTableOffset, args.object);
            OMFGOutlineHeader outh = omfg_parseOutline(GlyphData, int(outlineoff));
            src = omfg_resolveColor(args.color, args.isForeground, glyphColor) *
                  vec4(vec3(1.0), smoothstep(-glyphFactor, glyphFactor, omfg_glyphDistance(GlyphData, outh, uv)));
        }
        else if (cmd.type == 1u)
        {
            OMFGCommandArgFillColor args = omfg_parseCmdArgFillColor(GlyphData, cmd);
            src = omfg_resolveColor(args.color, args.isForeground, glyphColor);
        }
        else if (cmd.type == 2u)
        {
            int object = omfg_parseCmdArgi(GlyphData, cmd, 0);
            uint imgoff = omfg_parseObjectOffset(GlyphData, glyphId, glyphObjectTableOffset, object);

            OMFGImageHeader img = omfg_parseImage(GlyphData, int(imgoff));

            vec2 uva = (uv - vec2(0.0, glyphBbox.z));
            uva.y = 1.0 - uva.y;
            src = omfg_sampleImage(GlyphData, img.pixelsBase, img.width, img.height, uva);
        }
        else if (cmd.type == 3u)
        {
            OMFGCommandArgLinearGradient args = omfg_parseCmdArgLinearGradient(GlyphData, cmd);

            vec2 p0 = vec2(args.x0, args.y0);
            vec2 p1 = vec2(args.x1, args.y1);
            vec2 p2 = vec2(args.x2, args.y2);

            // Affine frame: u-axis = P1-P0 (color line), v-axis = P2-P1 (tilt/lateral)
            vec2 a = p1 - p0; // ax, ay
            vec2 b = p2 - p1; // bx, by
            float det = a.x * b.y - a.y * b.x;

            float offset;
            if (abs(det) > 1e-8)
            {
                // Non-degenerate: solve X = P0 + t*a + s*b for t (uses P1 AND P2)
                vec2 px = uv - p0;
                offset = (px.x * b.y - px.y * b.x) / det;
            }
            else
            {
                // Degenerate (P0,P1,P2 collinear / P0==P1 / P1==P2): fall back to P0->P1 only
                float L2 = dot(a, a);
                if (L2 > 1e-8)
                    offset = dot(uv - p0, a) / L2;
                else
                    offset = 0.0; // fully degenerate axis (P0 == P1)
            }

            uint colorstopoff = omfg_parseObjectOffset(GlyphData, glyphId, glyphObjectTableOffset, args.object);
            OMFGStopsHeader colorstops = omfg_parseStops(GlyphData, int(colorstopoff));
            offset = omfg_applyExtent(offset, colorstops.extentType);

            src = omfg_sampleStops(GlyphData, colorstops, offset, glyphColor);
        }
        else if (cmd.type == 5u)
        {
            OMFGCommandArgRadialGradient args = omfg_parseCmdArgRadialGradient(GlyphData, cmd);
            float d0 = sdf_ellipse(uv, vec2(args.x0, args.y0), vec2(args.r0x, args.r0y));
            float d1 = sdf_ellipse(uv, vec2(args.x1, args.y1), vec2(args.r1x, args.r1y));
            float offset = d0 / (d0 - d1);

            uint colorstopoff = omfg_parseObjectOffset(GlyphData, glyphId, glyphObjectTableOffset, args.object);
            OMFGStopsHeader colorstops = omfg_parseStops(GlyphData, int(colorstopoff));
            offset = omfg_applyExtent(offset, colorstops.extentType);

            src = omfg_sampleStops(GlyphData, colorstops, offset, glyphColor);
        }
        else if (cmd.type == 6u)
        {
            omfg_stack_push(st, omfg_parseCmdArgi(GlyphData, cmd, 0));
            continue;
        }
        else if (cmd.type == 7u)
        {
            omfg_stack_pop(st);
            continue;
        }

        src.a *= smoothstep(-glyphFactor, glyphFactor, clipSdf);
        src.rgb *= src.a;

        omfg_stack_update(st, src, comp_src_over);
    }

    outColor = omfg_stack_finish(st);
}
#endif
