#ifndef CAMERA_STRUCT_GLSL
#define CAMERA_STRUCT_GLSL

uniform Camera
{
    mat4 viewProj;
    vec4 nearFar;
    uint posXHigh, posYHigh, posZHigh;
    uint posXLow, posYLow, posZLow;
    float posXDiff, posYDiff, posZDiff;
}
camera;

#endif
