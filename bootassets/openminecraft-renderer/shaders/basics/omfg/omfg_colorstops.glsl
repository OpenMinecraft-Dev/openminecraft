#ifndef OM_COLORSTOPS_GLSL
#define OM_COLORSTOPS_GLSL
#include "basics/omfg/omfg.glsl"

// ============================================================
// Color Stops Sampling
// ============================================================

// Applies the extent rule (pad / repeat / reflect) to a gradient parameter 't'.
//   extentType = 0 : pad     (clamp handled by stop-range comparison inside sampleStops)
//   extentType = 1 : repeat  (period 1, wrap around)
//   extentType = 2 : reflect (period 2, triangle wave 0->1->0)
float omfg_applyExtent(float t, int extentType)
{
    if (extentType == 1)
        return fract(t);
    if (extentType == 2)
    {
        float m = mod(t, 2.0);
        return m <= 1.0 ? m : 2.0 - m;
    }
    return t; // pad: caller clamps via stop-range checks
}

// Samples a color-stop gradient at 'offset' using the stops referenced by 'h'.
//   - Applies the extent rule (pad / repeat / reflect) to 'offset'
//   - Stops are assumed sorted by ascending offset (COLRv1 / HarfBuzz guarantee)
//   - Returns straight (non-premultiplied) RGBA
//   - 'foreground' resolves isForeground=1 stops: RGB from fg, alpha from the
//     stop's low byte. isForeground=1 with color=0 naturally gives alpha=0
//     (fully transparent) without any special-case.
//
// Usage:
//     OMFGStopsHeader sh = omfg_parseStops(GlyphData, int(objOffset));
//     vec4 clr = omfg_sampleStops(GlyphData, sh, t, foreground);
//     clr.a *= coverage;                                  // optional: SDF/clip coverage
//     vec4 src = vec4(clr.rgb * clr.a, clr.a);            // premultiply
//     final = src + final * (1.0 - src.a);                // source-over
vec4 omfg_sampleStops(in samplerBuffer gbuf, in OMFGStopsHeader h, float offset, vec4 foreground)
{
    if (h.count <= 0)
        return vec4(0.0);

    // 1) Apply extent rule
    float t = omfg_applyExtent(offset, h.extentType);

    // 2) Fetch first stop
    OMFGStop first;
    omfg_iterateStop(gbuf, h.stopsBase, 0, h.count, first);

    // Single stop, or t before first stop -> clamp to first
    if (h.count == 1 || t <= first.offset)
        return omfg_resolveColor(first.color, first.isForeground, foreground);

    // 3) Linear scan for the bracketing pair
    OMFGStop prev = first;
    vec4 prevColor = omfg_resolveColor(prev.color, prev.isForeground, foreground);

    for (int i = 1; i < h.count; ++i)
    {
        OMFGStop cur;
        omfg_iterateStop(gbuf, h.stopsBase, i, h.count, cur);

        if (t <= cur.offset)
        {
            vec4 curColor = omfg_resolveColor(cur.color, cur.isForeground, foreground);

            float denom = cur.offset - prev.offset;
            if (denom <= 1e-6)
                return curColor; // duplicate offsets: hard jump

            float s = (t - prev.offset) / denom;
            return mix(prevColor, curColor, s);
        }

        prev = cur;
        prevColor = omfg_resolveColor(prev.color, prev.isForeground, foreground);
    }

    // 4) t beyond last stop -> clamp to last
    return prevColor;
}

#endif