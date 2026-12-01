#ifndef DEPTHWEIGHT_GLSL
#define DEPTHWEIGHT_GLSL

float depthweight_getDepth()
{
    float d = gl_FragCoord.z;

#ifndef VULKAN
    d = (d - 0.5) * 2;
#endif

    return d;
}

float depthweight_weight()
{
    return depthweight_getDepth() / 2 + 0.5;
}

#endif