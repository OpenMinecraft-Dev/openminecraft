#include "basics/omfg/omfg.glsl"

#ifndef OMFG_COMPOSITE_STACK_GLSL
#define OMFG_COMPOSITE_STACK_GLSL

// ===== Config =====
#ifndef OMFG_GROUP_DEPTH
#define OMFG_GROUP_DEPTH 8 // Max nesting depth (canvas included).
#endif

// ===== Layer stack struct =====
struct OMFGCompositeStack
{
    vec4 color[OMFG_GROUP_DEPTH]; // Accumulated premultiplied color per layer
    int mode[OMFG_GROUP_DEPTH];   // Composite mode used when this layer is popped
    int top;                      // Current stack-top index (0 = bottom canvas)
};

// ===== Internal: blend two premultiplied colors =====
// Inline simplified version; if omfg_composite already exists, just call it instead.
vec4 omfg_stack_blend(vec4 s, vec4 d, int mode)
{
    float sa = s.a, da = d.a;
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
    // Fallback for blend modes: degrade to SRC_OVER (wire up full omfg_composite for complete support)
    return vec4(s.rgb + d.rgb * (1.0 - sa), sa + da * (1.0 - sa));
}

// ===== Construct: create an empty stack =====
OMFGCompositeStack omfg_stack_make()
{
    OMFGCompositeStack st;
    st.top = 0;
    st.color[0] = vec4(0.0);    // Bottom canvas: transparent black
    st.mode[0] = comp_src_over; // Bottom mode is unused; set a default
    for (int i = 1; i < OMFG_GROUP_DEPTH; ++i)
    {
        st.color[i] = vec4(0.0);
        st.mode[i] = comp_src_over;
    }
    return st;
}

// ===== fetch: read the current top color =====
vec4 omfg_stack_fetch(in OMFGCompositeStack st)
{
    return st.color[st.top];
}

// ===== update: accumulate a color into the current top using the given mode =====
// Semantics: blend col into the top's existing content with mode, store result back on the top.
void omfg_stack_update(inout OMFGCompositeStack st, vec4 col, int mode)
{
    int t = st.top;
    st.color[t] = omfg_stack_blend(col, st.color[t], mode);
}

// ===== updateDirect: overwrite the top (mode untouched, handy for the first stroke in a group) =====
void omfg_stack_set(inout OMFGCompositeStack st, vec4 col)
{
    st.color[st.top] = col;
}

// ===== push: push a new layer, recording the mode used when it is later popped =====
// Returns success (false = stack overflow; caller may discard or degrade).
bool omfg_stack_push(inout OMFGCompositeStack st, int mode)
{
    int nt = st.top + 1;
    if (nt >= OMFG_GROUP_DEPTH)
        return false; // overflow
    st.top = nt;
    st.color[nt] = vec4(0.0); // new layer starts transparent
    st.mode[nt] = mode;       // record: use this mode to blend back when popped
    return true;
}

// ===== pop: pop the top and blend it into the new top using the top's recorded mode =====
void omfg_stack_pop(inout OMFGCompositeStack st)
{
    if (st.top <= 0)
        return; // bottom cannot be popped; guard against underflow
    int t = st.top;
    vec4 topColor = st.color[t];
    int m = st.mode[t];
    st.top = t - 1;
    // Blend topColor back into the new top using the popped layer's mode
    st.color[st.top] = omfg_stack_blend(topColor, st.color[st.top], m);
}

// ===== Get the final result (stack should hold only the bottom canvas) =====
vec4 omfg_stack_finish(in OMFGCompositeStack st)
{
    return st.color[0];
}

#endif