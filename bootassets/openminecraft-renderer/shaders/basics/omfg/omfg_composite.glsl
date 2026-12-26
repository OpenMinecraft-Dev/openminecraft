#ifndef OMFG_COMPOSITE_GLSL
#define OMFG_COMPOSITE_GLSL

vec3 omfg_unpremul(vec4 p)
{
    return p.a > 1e-6 ? p.rgb / p.a : vec3(0.0);
}

float omfg_lum(vec3 c)
{
    return dot(c, vec3(0.3, 0.59, 0.11));
}

vec3 omfg_set_lum(vec3 c, float l)
{
    float d = l - omfg_lum(c);
    return clamp(c + d, 0.0, 1.0);
}

vec3 omfg_set_sat(vec3 c, float s)
{
    vec3 mx = max(c, max(c.yzx, c.zxy));
    float cmax = max(c.r, max(c.g, c.b));
    float cmin = min(c.r, min(c.g, c.b));
    float cmid = c.r + c.g + c.b - cmax - cmin;

    vec3 outc = c;
    if (cmax > cmin)
    {
        if (cmid > cmin)
            outc.r = ((c.r - cmin) * s) / (cmax - cmin);
        else
            outc.r = 0.0;

        if (cmid > cmin)
            outc.g = ((c.g - cmin) * s) / (cmax - cmin);
        else
            outc.g = 0.0;

        if (cmid > cmin)
            outc.b = ((c.b - cmin) * s) / (cmax - cmin);
        else
            outc.b = 0.0;

        outc += cmax - cmin < s ? (s - (cmax - cmin)) : 0.0; // 补足到 s
        outc = clamp(outc, 0.0, 1.0);
    }
    return outc;
}

float omfg_sat(vec3 c)
{
    return max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b));
}

float omfg_blend_B_comp(float cb, float cs, int mode)
{
    if (mode == comp_multiply)
        return cb * cs;
    if (mode == comp_screen)
        return cb + cs - cb * cs;
    if (mode == comp_overlay)
        return cb < 0.5 ? 2.0 * cb * cs : 1.0 - 2.0 * (1.0 - cb) * (1.0 - cs);
    if (mode == comp_darken)
        return min(cb, cs);
    if (mode == comp_lighten)
        return max(cb, cs);
    if (mode == comp_color_dodge)
    {
        if (cb <= 0.0)
            return 0.0;
        if (cs >= 1.0)
            return 1.0;
        return min(cb / (1.0 - cs), 1.0);
    }
    if (mode == comp_color_burn)
    {
        if (cb >= 1.0)
            return 1.0;
        if (cs <= 0.0)
            return 0.0;
        return 1.0 - min((1.0 - cb) / cs, 1.0);
    }
    if (mode == comp_hard_light)
        return cs < 0.5 ? 2.0 * cb * cs : 1.0 - 2.0 * (1.0 - cb) * (1.0 - cs);
    if (mode == comp_soft_light)
    {
        // PDF / COLRv1 soft-light
        if (cs <= 0.5)
            return cb - (1.0 - 2.0 * cs) * cb * (1.0 - cb);
        else
        {
            float d = cb <= 0.25 ? ((16.0 * cb - 12.0) * cb - 3.0) * cb : sqrt(cb);
            return cb + (2.0 * cs - 1.0) * (d - cb);
        }
    }
    if (mode == comp_difference)
        return abs(cb - cs);
    if (mode == comp_exclusion)
        return cb + cs - 2.0 * cb * cs;
    return cs; // 兜底
}

vec3 omfg_blend_B_hsl(vec3 cb, vec3 cs, int mode)
{
    if (mode == comp_hsl_hue)
        return omfg_set_lum(omfg_set_sat(cs, omfg_sat(cb)), omfg_lum(cb));
    if (mode == comp_hsl_sat)
        return omfg_set_lum(omfg_set_sat(cb, omfg_sat(cs)), omfg_lum(cb));
    if (mode == comp_hsl_color)
        return omfg_set_lum(cs, omfg_lum(cb));
    if (mode == comp_hsl_lum)
        return omfg_set_lum(cb, omfg_lum(cs));
    return cs;
}

vec4 omfg_composite(vec4 s, vec4 d, int mode)
{
    float sa = s.a, da = d.a;

    // ---- Porter-Duff ----
    if (mode == comp_clear)
        return vec4(0.0);
    if (mode == comp_src)
        return s;
    if (mode == comp_dest)
        return d;
    if (mode == comp_src_over)
        return vec4(s.rgb + d.rgb * (1.0 - sa), sa + da * (1.0 - sa));
    if (mode == comp_dest_over)
        return vec4(d.rgb + s.rgb * (1.0 - da), da + sa * (1.0 - da));
    if (mode == comp_src_in)
        return s * da;
    if (mode == comp_dest_in)
        return d * sa;
    if (mode == comp_src_out)
        return s * (1.0 - da);
    if (mode == comp_dest_out)
        return d * (1.0 - sa);
    if (mode == comp_src_atop)
        return vec4(s.rgb * da + d.rgb * (1.0 - sa), da);
    if (mode == comp_dest_atop)
        return vec4(d.rgb * sa + s.rgb * (1.0 - da), sa);
    if (mode == comp_xor)
        return s * (1.0 - da) + d * (1.0 - sa);
    if (mode == comp_plus)
        return min(s + d, 1.0);

    // ---- Blend modes (W3C/PDF) ----
    vec3 cs = omfg_unpremul(s);
    vec3 cb = omfg_unpremul(d);

    vec3 B;
    if (mode == comp_hsl_hue || mode == comp_hsl_sat || mode == comp_hsl_color || mode == comp_hsl_lum)
        B = omfg_blend_B_hsl(cb, cs, mode);
    else
        B = vec3(omfg_blend_B_comp(cb.r, cs.r, mode), omfg_blend_B_comp(cb.g, cs.g, mode),
                 omfg_blend_B_comp(cb.b, cs.b, mode));

    vec3 cr = (1.0 - da) * cs + (1.0 - sa) * cb + B * sa * da;
    float ao = sa + da - sa * da;
    return vec4(cr * ao, ao);
}

#endif