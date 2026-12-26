#ifndef SDF_ELLIPSE_GLSL
#define SDF_ELLIPSE_GLSL

float sdf_ellipse(vec2 p, vec2 c, vec2 r)
{
    p = c - p;
    if (r.x <= 1e-6 || r.y <= 1e-6)
    {
        return length(p);
    }
    float k0 = length(p / r);
    float k1 = length(p / (r * r));
    return k0 * (k0 - 1.0) / max(k1, 1e-6);
}

#endif