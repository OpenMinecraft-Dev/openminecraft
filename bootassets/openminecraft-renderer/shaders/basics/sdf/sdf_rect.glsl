#ifndef SDF_RECT_GLSL
#define SDF_RECT_GLSL

// [xmin, ymin, xmax, ymax]
float sdf_rect_raw(vec2 p, vec4 rect)
{
    vec2 q = max(rect.xy - p, p - rect.zw);
    return length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0);
}

#endif