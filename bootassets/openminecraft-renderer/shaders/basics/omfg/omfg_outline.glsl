#ifndef OMFG_OUTLINE_GLSL
#define OMFG_OUTLINE_GLSL

#include "basics/omfg/omfg.glsl"
#include "basics/sdf/sdf_text.glsl"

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
float omfg_glyphDistance(in samplerBuffer gbuf, in OMFGOutlineHeader o, vec2 uv)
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

#endif