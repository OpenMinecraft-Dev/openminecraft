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
layout(location = 1) out vec4 glyphBbox;
layout(location = 2) flat out float glyphFactor;
layout(location = 3) flat out int glyphId;
layout(location = 4) flat out uint glyphObjectTableOffset;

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
}
#endif

#ifdef FRAGMENT_SHADER
#include "basics/omfg/omfg.glsl"
#include "basics/sdf/sdf_text.glsl"

layout(location = 0) in vec2 glyphUv;
layout(location = 1) in vec4 glyphBbox;
layout(location = 2) flat in float glyphFactor;
layout(location = 3) flat in int glyphId;
layout(location = 4) flat in uint glyphObjectTableOffset;

layout(location = 0) out vec4 outColor;

uniform ScreenData
{
    float width;
    float height;
}
ubo;
uniform samplerBuffer GlyphData;

// Requires: OMFG GLSL helpers already included
//   struct OMFGOutlineHeader { bbox, curveCount, curvesBase, beginBase,
//                              segBase, totalSegs, endOffset };
//   omfg_parseOutline, omfg_iterateCurve, omfg_iterateBeginPoint,
//   omfg_iterateSegment

// ============================================================
// Compute signed distance to an OMFG outline at point 'uv' (local space).
//   - Negative: inside
//   - Positive: outside
//
// 'o' must have been produced by omfg_parseOutline(gbuf, objOffset).
// 'uv' must already be in the outline's local (em) space, i.e. after
// applying the M_inv transform of the command that references this outline.
// ============================================================
float glyphDistance(in samplerBuffer gbuf, in OMFGOutlineHeader o, vec2 uv)
{
    uv.y += 1e-5;
    int segIdx = 0;
    float minDist = 1e10;
    int winding = 0;

    for (int i = 0; i < o.curveCount; ++i)
    {
        // Number of segments in this subpath
        int numSegs;
        omfg_iterateCurve(gbuf, o.curvesBase, i, o.curveCount, numSegs);

        // Start point of this subpath
        vec2 currentPos;
        omfg_iterateBeginPoint(gbuf, o.beginBase, i, o.curveCount, currentPos);

        for (int j = 0; j < numSegs; ++j)
        {
            // Fetch next segment (target = curve.xy, control = curve.zw)
            //   control = (INF, INF) -> line
            //   otherwise            -> quadratic Bézier
            vec2 target, control;
            omfg_iterateSegment(gbuf, o.segBase, segIdx, o.totalSegs, target, control);
            ++segIdx;

            bool isLine = isinf(control.x);

            // --- distance ---
            if (isLine)
            {
                minDist = min(minDist, sdf_distanceToLineSegment(uv, currentPos, target));
            }
            else
            {
                minDist = min(minDist, sdf_distanceToQuadraticBezier(uv, currentPos, control, target));
            }

            // --- winding number ---
            if (isLine)
            {
                float t;
                if (sdf_intersectLineY(uv.y, currentPos, target, t) > 0)
                {
                    float x = mix(currentPos.x, target.x, t);
                    if (x < uv.x)
                    {
                        float dydt = target.y - currentPos.y;
                        if (abs(dydt) > DERIVATIVE_THRESHOLD)
                        {
                            winding += (dydt > 0.0) ? 1 : -1;
                        }
                    }
                }
            }
            else
            {
                float t1, t2;
                int hits = sdf_intersectQuadraticY(uv.y, currentPos, control, target, t1, t2);
                for (int h = 0; h < hits; ++h)
                {
                    float t = (h == 0) ? t1 : t2;
                    float x = sdf_evalQuadraticX(t, currentPos, control, target);
                    if (x < uv.x)
                    {
                        float dydt = sdf_derivativeQuadraticY(t, currentPos, control, target);
                        if (abs(dydt) > DERIVATIVE_THRESHOLD)
                        {
                            winding += (dydt > 0.0) ? 1 : -1;
                        }
                    }
                }
            }

            currentPos = target;
        }
    }

    // Negative inside, positive outside.
    return minDist * (2.0 * step(0.3, abs(float(winding))) - 1.0);
}

void main()
{
    float unused = ubo.width;

    float bboxMargin = max(glyphFactor * 2.0, 1e-4);
    if (glyphUv.x < glyphBbox.x - bboxMargin || glyphUv.x > glyphBbox.y + bboxMargin ||
        glyphUv.y < glyphBbox.z - bboxMargin || glyphUv.y > glyphBbox.w + bboxMargin)
    {
        discard;
    }

    uint outlineoff = omfg_parseObjectOffset(GlyphData, glyphId, glyphObjectTableOffset, 0);
    OMFGOutlineHeader outh = omfg_parseOutline(GlyphData, int(outlineoff));

    outColor = vec4(vec3(1.0), smoothstep(-glyphFactor, glyphFactor, glyphDistance(GlyphData, outh, glyphUv)));
}
#endif
