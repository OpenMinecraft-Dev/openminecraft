#ifndef VERTEXGEN_GLSL
#define VERTEXGEN_GLSL

const vec2 ndc[6] =
    vec2[6](vec2(-1.0, -1.0), vec2(-1.0, 1.0), vec2(1.0, 1.0), vec2(1.0, 1.0), vec2(1.0, -1.0), vec2(-1.0, -1.0));

const vec2 normal[6] =
    vec2[6](vec2(0.0, 0.0), vec2(0.0, 1.0), vec2(1.0, 1.0), vec2(1.0, 1.0), vec2(1.0, 0.0), vec2(0.0, 0.0));

// 4-vertex quad (with index buffer 0,1,2,2,3,0):
// Produces exactly the same two triangles as the 6-vertex version above, but runs the vertex shader only 4 times.
const vec2 normal4[4] = vec2[4](vec2(0.0, 0.0), vec2(0.0, 1.0), vec2(1.0, 1.0), vec2(1.0, 0.0));
const vec2 normal4ccw[4] = vec2[4](vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(1.0, 1.0), vec2(0.0, 1.0));

const vec3 cube[36] = vec3[36](
    // ---- +Z ----
    vec3(-0.5, -0.5, 0.5), vec3(0.5, 0.5, 0.5), vec3(0.5, -0.5, 0.5), vec3(-0.5, -0.5, 0.5), vec3(-0.5, 0.5, 0.5),
    vec3(0.5, 0.5, 0.5),

    // ---- -Z ----
    vec3(0.5, -0.5, -0.5), vec3(-0.5, 0.5, -0.5), vec3(-0.5, -0.5, -0.5), vec3(0.5, -0.5, -0.5), vec3(0.5, 0.5, -0.5),
    vec3(-0.5, 0.5, -0.5),

    // ---- -X ----
    vec3(-0.5, -0.5, -0.5), vec3(-0.5, 0.5, 0.5), vec3(-0.5, -0.5, 0.5), vec3(-0.5, -0.5, -0.5), vec3(-0.5, 0.5, -0.5),
    vec3(-0.5, 0.5, 0.5),

    // ---- +X ----
    vec3(0.5, -0.5, 0.5), vec3(0.5, 0.5, -0.5), vec3(0.5, -0.5, -0.5), vec3(0.5, -0.5, 0.5), vec3(0.5, 0.5, 0.5),
    vec3(0.5, 0.5, -0.5),

    // ---- +Y ----
    vec3(-0.5, 0.5, 0.5), vec3(0.5, 0.5, -0.5), vec3(0.5, 0.5, 0.5), vec3(-0.5, 0.5, 0.5), vec3(-0.5, 0.5, -0.5),
    vec3(0.5, 0.5, -0.5),

    // ---- -Y ----
    vec3(-0.5, -0.5, -0.5), vec3(0.5, -0.5, 0.5), vec3(0.5, -0.5, -0.5), vec3(-0.5, -0.5, -0.5), vec3(-0.5, -0.5, 0.5),
    vec3(0.5, -0.5, 0.5));

int vertexgen_instanceid()
{
#ifdef VULKAN
    return gl_InstanceIndex;
#else
    return gl_InstanceID;
#endif
}

int vertexgen_id()
{
#ifdef VULKAN
    return gl_VertexIndex;
#else
    return gl_VertexID;
#endif
}

vec2 vertexgen_quad_normal()
{
    return normal[vertexgen_id()];
}

vec2 vertexgen_quad_normal_ccw()
{
    return normal[5 - vertexgen_id()];
}

vec2 vertexgen_quad_normal4()
{
    return normal4[vertexgen_id()];
}

vec2 vertexgen_quad_normal4_ccw()
{
    return normal4ccw[vertexgen_id()];
}

vec2 vertexgen_quad_ndc()
{
    return ndc[vertexgen_id()];
}

vec3 vertexgen_cube()
{
    return cube[vertexgen_id()];
}

// UV LUT for vertexgen_cube(). One entry per cube vertex, in the same order
// as the cube array (+Z, -Z, -X, +X, +Y, -Y; two triangles per face).
const vec2 cubeUV[36] = vec2[36](
    // +Z
    vec2(0.0, 0.0), vec2(1.0, 1.0), vec2(1.0, 0.0),
    vec2(0.0, 0.0), vec2(0.0, 1.0), vec2(1.0, 1.0),
    // -Z
    vec2(0.0, 0.0), vec2(1.0, 1.0), vec2(1.0, 0.0),
    vec2(0.0, 0.0), vec2(0.0, 1.0), vec2(1.0, 1.0),
    // -X
    vec2(0.0, 0.0), vec2(1.0, 1.0), vec2(1.0, 0.0),
    vec2(0.0, 0.0), vec2(0.0, 1.0), vec2(1.0, 1.0),
    // +X
    vec2(0.0, 0.0), vec2(1.0, 1.0), vec2(1.0, 0.0),
    vec2(0.0, 0.0), vec2(0.0, 1.0), vec2(1.0, 1.0),
    // +Y
    vec2(0.0, 0.0), vec2(1.0, 1.0), vec2(1.0, 0.0),
    vec2(0.0, 0.0), vec2(0.0, 1.0), vec2(1.0, 1.0),
    // -Y
    vec2(0.0, 0.0), vec2(1.0, 1.0), vec2(1.0, 0.0),
    vec2(0.0, 0.0), vec2(0.0, 1.0), vec2(1.0, 1.0));

vec2 vertexgen_cubeuv()
{
    return cubeUV[vertexgen_id()];
}

#endif
