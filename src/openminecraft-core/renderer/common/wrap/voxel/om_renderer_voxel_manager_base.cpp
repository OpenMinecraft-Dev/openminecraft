#include "glm/ext/matrix_transform.hpp"
#include "glm/ext/vector_float3.hpp"
#include "glm/fwd.hpp"
#include "glm/geometric.hpp"
#include "openminecraft/renderer/common/om_renderer_object_ref.hpp"
#include "openminecraft/renderer/common/om_renderer_texture.hpp"
#include "openminecraft/renderer/common/wrap/om_renderer_segbuf.hpp"
#include "openminecraft/renderer/common/wrap/om_renderer_segbuf.hpp"
#include "openminecraft/renderer/common/wrap/om_renderer_temptarget.hpp"
#include "openminecraft-shell/data/block/om_block_registry.hpp"
#include "openminecraft-shell/data/block/om_blockstate_registry.hpp"
#include "openminecraft/renderer/common/wrap/voxel/om_renderer_voxel_manager.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include "openminecraft/renderer/common/basics/om_camera.hpp"
#include "openminecraft/renderer/common/basics/om_vertex_format.hpp"
#include "openminecraft/renderer/common/om_renderer_buffer.hpp"
#include "openminecraft/renderer/common/om_renderer_pipeline.hpp"
#include "openminecraft/renderer/common/om_renderer_rendertarget.hpp"
#include "openminecraft/renderer/common/om_renderer_task.hpp"
#include "openminecraft/renderer/common/wrap/voxel/om_renderer_voxel_objects.hpp"
#include "openminecraft/renderer/om_renderer_layer.hpp"
#include "openminecraft/world/om_world_chunk.hpp"
#include "openminecraft/world/om_world_chunkmanager.hpp"
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <random>
#include <vector>

namespace openminecraft::renderer::common::wrap::voxel
{

static constexpr uint32_t voxelDrawGranularity = 1024u * 1024u;

static auto roundedInstanceCount(uint32_t usedBytes, uint32_t elementSize) -> uint32_t
{
    if (usedBytes == 0 || elementSize == 0)
    {
        return 0;
    }

    const uint64_t roundedBytes =
        (static_cast<uint64_t>(usedBytes) + voxelDrawGranularity - 1) / voxelDrawGranularity * voxelDrawGranularity;
    return static_cast<uint32_t>((roundedBytes + elementSize - 1) / elementSize);
}

static auto roundedLayerBytes(uint32_t usedBytes) -> uint32_t
{
    return static_cast<uint32_t>((static_cast<uint64_t>(usedBytes) + voxelDrawGranularity - 1) / voxelDrawGranularity *
                                 voxelDrawGranularity);
}

OMVoxelManager::OMVoxelManager(
    OMRenderer *renderer, OMRendererRenderTarget *resolveTarget, const std::string &texTag,
    const std::string &texSecTag, const std::string &plainTexTag, std::shared_ptr<world::OMChunkManager<16>> man,
    std::function<void(bool)> recordTask, OMVoxelHandler *handler,
    std::function<uint32_t(uint32_t, uint64_t, uint64_t, uint64_t, int, int, int)> modelFetcher,
    OMVoxelColorManager *colorman, const std::string &sunTag, const std::string &moonTag, const std::string &cloudTag,
    std::vector<bool> cloudStats, std::shared_ptr<OMChunkPaletteProvider> paletteProvider, int renderDistance,
    uint32_t airId)
    : logger("OMVoxelManager", this)
{
    this->chunkRenderDistance = std::clamp(renderDistance, 2, 64);
    this->recordTask = recordTask;
    this->renderer = renderer;
    this->chunkManager = man;
    this->airBlockState = airId;
    this->voxelHandler = handler;
    this->paletteProvider = paletteProvider;
    this->compiler.paletteProvider = this->paletteProvider;
    this->modelFetcher = modelFetcher;
    this->colorManager = colorman;
    this->sunTex = OMRendererTextureRef(renderer, sunTag);
    this->moonTex = OMRendererTextureRef(renderer, moonTag);
    this->cloudTex = OMRendererTextureRef(renderer, cloudTag);
    this->cloudStats = cloudStats;

    delete compiler.handler;
    compiler.handler = voxelHandler;
    compiler.modelFetcher = modelFetcher;

    compilerPool = new OMVoxelCompilerPool(*man.get(), compiler, 12, airId);

    cutoutTargetMS = new OMRendererTempTarget(renderer, "voxel.cutout.ms");
    cutoutTargetMS->setStoreDepth(true);
    cutoutTargetMS->construct(renderer->getExtent(), samples);

    translucentTargetMS = new OMRendererTempTarget(renderer, "voxel.translucent.ms");
    translucentTargetMS->additionalTexFormats.push_back(R16G16B16A16Sfloat);
    translucentTargetMS->setClearDepth(false);
    translucentTargetMS->construct(renderer->getExtent(), samples, true);

    cloudTargetMS = new OMRendererTempTarget(renderer, "voxel.cloud.ms");
    cloudTargetMS->additionalTexFormats.push_back(R16G16B16A16Sfloat);
    cloudTargetMS->setClearDepth(false);
    cloudTargetMS->setStoreDepth(false);
    cloudTargetMS->construct(renderer->getExtent(), samples);

    cloudTarget = new OMRendererTempTarget(renderer, "voxel.cloud");
    cloudTarget->additionalTexFormats.push_back(R16G16B16A16Sfloat);
    cloudTarget->construct(renderer->getExtent());

    cutoutTarget = new OMRendererTempTarget(renderer, "voxel.cutout");
    cutoutTarget->setClearDepth(false);
    cutoutTarget->construct(renderer->getExtent());
    translucentTarget = new OMRendererTempTarget(renderer, "voxel.translucent");
    translucentTarget->additionalTexFormats.push_back(R16G16B16A16Sfloat);
    lightmap = new OMRendererTempTarget(renderer, "voxel.lightmap");
    lightmap->construct({16.0, 16.0}, 1, true);

    basics::OMVertexFormat voxelFormat, voxelDebug, voxelComplexFormat, simpleFormat, starFormat, cloudFormat,
        voxelFluidFormat, voxelEntityFormat;
    simpleFormat.nextGroup()->decideStruct();
    voxelFormat.setInstance()
        ->appendPart("voxelBasic", basics::Integer)
        ->appendPart("voxelMetadata", basics::Integer)
        ->appendPart("voxelExtra", basics::Integer)
        ->appendPart("voxelExtra2", basics::Integer)
        ->appendPart("voxelColormap", basics::Integer)
        ->appendPart("voxelLighting", basics::Integer)
        ->appendPart("voxelLighting2", basics::Integer)
        ->nextGroup()
        ->decideStruct();

    voxelFluidFormat.setInstance()
        ->appendPart("voxelBasic", basics::Integer)
        ->appendPart("voxelMetadata", basics::Integer)
        ->appendPart("voxelFluidHeights", basics::Integer)
        ->appendPart("voxelColormap", basics::Integer)
        ->appendPart("voxelLighting", basics::Integer)
        ->appendPart("voxelLighting2", basics::Integer)
        ->nextGroup()
        ->decideStruct();

    voxelDebug.appendPart("voxelPos", basics::Vec4f)
        ->appendPart("voxelOther", basics::Vec4f)
        ->nextGroup()
        ->decideStruct();
    voxelComplexFormat.setInstance()
        ->appendPart("voxelBasic", basics::Integer)
        ->appendPart("voxelMetadata", basics::Integer)
        ->appendPart("voxelOffset", basics::Vec3f)
        ->appendPart("voxelUV0", basics::Vec2f)
        ->appendPart("voxelUV1", basics::Vec2f)
        ->appendPart("voxelRotationAngle", basics::Float)
        ->appendPart("voxelRotationCenter", basics::Vec3f)
        ->appendPart("voxelSize", basics::Vec3f)
        ->appendPart("voxelRotationAngleExt1", basics::Float)
        ->appendPart("voxelRotationAngleExt2", basics::Float)
        ->appendPart("voxelColormap", basics::Integer)
        ->appendPart("voxelLighting", basics::Integer)
        ->appendPart("voxelLighting2", basics::Integer)
        ->nextGroup()
        ->decideStruct();

    starFormat.setInstance()
        ->appendPart("starCenter", basics::Vec3f)
        ->appendPart("starZrot", basics::Float)
        ->appendPart("starSize", basics::Float)
        ->nextGroup()
        ->decideStruct();

    cloudFormat.setInstance()->appendPart("cloudInfo", basics::Integer)->nextGroup()->decideStruct();

    voxelEntityFormat.setInstance()->appendPart("entityId", basics::Integer)->nextGroup()->decideStruct();

    pipeline =
        renderer->createPipeline()
            ->input(UniformBuffer)
            ->inputName("Camera")
            ->input(UniformTexelBuffer)
            ->inputName("inChunkPos")
            ->input(UniformBuffer)
            ->inputName("FogData")
            ->input(ImageSampler)
            ->inputName("inLightmap")
            ->input(ImageSampler)
            ->inputName("inTexture")
            ->input(ImageSampler)
            ->inputName("inTextureSec")
            ->output(cutoutTargetMS->target())
            ->samples(samples)
            ->setCullMode(renderer::common::Back)
            ->setFrontClockwise(true)
            ->shader(
                renderer->shaderManager.preprocess("core/voxel/voxel.frag.glsl", Fragment, GLSLSource, voxelFormat))
            ->shader(renderer->shaderManager.preprocess("core/voxel/voxel.vert.glsl", Vertex, GLSLSource, voxelFormat))
            ->format(voxelFormat)
            ->blendFunc({SrcAlpha, OneMinusSrcAlpha, SrcAlpha, OneMinusSrcAlpha})
            ->blend(true)
            ->depth(true, true)
            ->depthOp(LessOrEqual)
            ->buildN();

    complexPipeline = renderer->createPipeline()
                          ->input(UniformBuffer)
                          ->inputName("Camera")
                          ->input(UniformTexelBuffer)
                          ->inputName("inChunkPos")
                          ->input(UniformBuffer)
                          ->inputName("FogData")
                          ->input(ImageSampler)
                          ->inputName("inLightmap")
                          ->input(ImageSampler)
                          ->inputName("inTexture")
                          ->input(ImageSampler)
                          ->inputName("inTextureSec")
                          ->output(cutoutTargetMS->target())
                          ->samples(samples)
                          ->setCullMode(renderer::common::Back)
                          ->setFrontClockwise(true)
                          ->shader(renderer->shaderManager.preprocess("core/voxel/voxelcomplex.frag.glsl", Fragment,
                                                                      GLSLSource, voxelComplexFormat))
                          ->shader(renderer->shaderManager.preprocess("core/voxel/voxelcomplex.vert.glsl", Vertex,
                                                                      GLSLSource, voxelComplexFormat))
                          ->format(voxelComplexFormat)
                          ->blendFunc({SrcAlpha, OneMinusSrcAlpha, SrcAlpha, OneMinusSrcAlpha})
                          ->blend(true)
                          ->depth(true, true)
                          ->depthOp(LessOrEqual)
                          ->buildN();
    fluidPipeline = renderer->createPipeline()
                        ->input(UniformBuffer)
                        ->inputName("Camera")
                        ->input(UniformTexelBuffer)
                        ->inputName("inChunkPos")
                        ->input(UniformBuffer)
                        ->inputName("FogData")
                        ->input(ImageSampler)
                        ->inputName("inLightmap")
                        ->input(ImageSampler)
                        ->inputName("inTexture")
                        ->input(ImageSampler)
                        ->inputName("inTextureSec")
                        ->output(cutoutTargetMS->target())
                        ->samples(samples)
                        ->setCullMode(renderer::common::None)
                        ->setFrontClockwise(true)
                        ->shader(renderer->shaderManager.preprocess("core/voxel/voxelfluid.frag.glsl", Fragment,
                                                                    GLSLSource, voxelFluidFormat))
                        ->shader(renderer->shaderManager.preprocess("core/voxel/voxelfluid.vert.glsl", Vertex,
                                                                    GLSLSource, voxelFluidFormat))
                        ->format(voxelFluidFormat)
                        ->blendFunc({SrcAlpha, OneMinusSrcAlpha, SrcAlpha, OneMinusSrcAlpha})
                        ->blend(true)
                        ->depth(true, true)
                        ->depthBias(true, -1.0f, -2.0f)
                        ->depthOp(LessOrEqual)
                        ->buildN();
    translucentPipeline =
        renderer->createPipeline()
            ->input(UniformBuffer)
            ->inputName("Camera")
            ->input(UniformTexelBuffer)
            ->inputName("inChunkPos")
            ->input(UniformBuffer)
            ->inputName("FogData")
            ->input(ImageSampler)
            ->inputName("inLightmap")
            ->input(ImageSampler)
            ->inputName("inTexture")
            ->input(ImageSampler)
            ->inputName("inTextureSec")
            ->output(translucentTargetMS->target())
            ->samples(samples)
            ->setCullMode(renderer::common::None)
            ->setFrontClockwise(true)
            ->shader(
                renderer->shaderManager.preprocess("core/voxel/voxel.oit.frag.glsl", Fragment, GLSLSource, voxelFormat))
            ->shader(renderer->shaderManager.preprocess("core/voxel/voxel.vert.glsl", Vertex, GLSLSource, voxelFormat))
            ->format(voxelFormat)
            ->blendFunc({One, One, One, One})
            ->blendFunc({Zero, OneMinusSrcAlpha, Zero, OneMinusSrcAlpha})
            ->blend(true)
            ->depth(true, false)
            ->depthOp(LessOrEqual)
            ->buildN();
    translucentComplexPipeline =
        renderer->createPipeline()
            ->input(UniformBuffer)
            ->inputName("Camera")
            ->input(UniformTexelBuffer)
            ->inputName("inChunkPos")
            ->input(UniformBuffer)
            ->inputName("FogData")
            ->input(ImageSampler)
            ->inputName("inLightmap")
            ->input(ImageSampler)
            ->inputName("inTexture")
            ->input(ImageSampler)
            ->inputName("inTextureSec")
            ->output(translucentTargetMS->target())
            ->samples(samples)
            ->setCullMode(renderer::common::None)
            ->setFrontClockwise(true)
            ->shader(renderer->shaderManager.preprocess("core/voxel/voxelcomplex.oit.frag.glsl", Fragment, GLSLSource,
                                                        voxelComplexFormat))
            ->shader(renderer->shaderManager.preprocess("core/voxel/voxelcomplex.vert.glsl", Vertex, GLSLSource,
                                                        voxelComplexFormat))
            ->format(voxelComplexFormat)
            ->blendFunc({One, One, One, One})
            ->blendFunc({Zero, OneMinusSrcAlpha, Zero, OneMinusSrcAlpha})
            ->blend(true)
            ->depth(true, false)
            ->depthOp(LessOrEqual)
            ->buildN();
    translucentFluidPipeline = renderer->createPipeline()
                                   ->input(UniformBuffer)
                                   ->inputName("Camera")
                                   ->input(UniformTexelBuffer)
                                   ->inputName("inChunkPos")
                                   ->input(UniformBuffer)
                                   ->inputName("FogData")
                                   ->input(ImageSampler)
                                   ->inputName("inLightmap")
                                   ->input(ImageSampler)
                                   ->inputName("inTexture")
                                   ->input(ImageSampler)
                                   ->inputName("inTextureSec")
                                   ->output(translucentTargetMS->target())
                                   ->samples(samples)
                                   ->setCullMode(renderer::common::None)
                                   ->setFrontClockwise(true)
                                   ->shader(renderer->shaderManager.preprocess("core/voxel/voxelfluid.oit.frag.glsl",
                                                                               Fragment, GLSLSource, voxelFluidFormat))
                                   ->shader(renderer->shaderManager.preprocess("core/voxel/voxelfluid.vert.glsl",
                                                                               Vertex, GLSLSource, voxelFluidFormat))
                                   ->format(voxelFluidFormat)
                                   ->blendFunc({One, One, One, One})
                                   ->blendFunc({Zero, OneMinusSrcAlpha, Zero, OneMinusSrcAlpha})
                                   ->blend(true)
                                   ->depth(true, false)
                                   ->depthBias(true, 1.0f, 2.0f)
                                   ->depthOp(LessOrEqual)
                                   ->buildN();

    debugPipeline = renderer->createPipeline()
                        ->input(UniformBuffer)
                        ->inputName("Camera")
                        ->input(UniformBuffer)
                        ->inputName("DebugData")
                        ->primitiveType(TriangleList)
                        ->output(resolveTarget)
                        ->samples(1)
                        ->shader(renderer->shaderManager.preprocess("core/voxel/voxeldebug.frag.glsl", Fragment,
                                                                    GLSLSource, voxelDebug))
                        ->shader(renderer->shaderManager.preprocess("core/voxel/voxeldebug.vert.glsl", Vertex,
                                                                    GLSLSource, voxelDebug))
                        ->format(voxelDebug)
                        ->blendFunc({SrcAlpha, OneMinusSrcAlpha, SrcAlpha, OneMinusSrcAlpha})
                        ->blend(true)
                        ->depth(true, true)
                        ->depthBias(true, -1.0f, -1.0f)
                        ->depthOp(LessOrEqual)
                        ->buildN();

    skyDiscPipeline = renderer->createPipeline()
                          ->input(UniformBuffer)
                          ->inputName("Camera")
                          ->input(UniformBuffer)
                          ->inputName("SkyDiscData")
                          ->output(cutoutTargetMS->target())
                          ->samples(samples)
                          ->primitiveType(TriangleFan)
                          ->shader(renderer->shaderManager.preprocess("core/voxel/skydisc.frag.glsl", Fragment,
                                                                      GLSLSource, simpleFormat))
                          ->shader(renderer->shaderManager.preprocess("core/voxel/skydisc.vert.glsl", Vertex,
                                                                      GLSLSource, simpleFormat))
                          ->format(simpleFormat)
                          ->blendFunc({SrcAlpha, OneMinusSrcAlpha, SrcAlpha, OneMinusSrcAlpha})
                          ->blend(true)
                          ->depth(false, true)
                          ->depthOp(Greater)
                          ->buildN();

    lowerSkyDiscPipeline = renderer->createPipeline()
                               ->input(UniformBuffer)
                               ->inputName("Camera")
                               ->input(UniformBuffer)
                               ->inputName("SkyDiscData")
                               ->output(cutoutTargetMS->target())
                               ->samples(samples)
                               ->primitiveType(TriangleFan)
                               ->shader(renderer->shaderManager.preprocess("core/voxel/skydisc.frag.glsl", Fragment,
                                                                           GLSLSource, simpleFormat))
                               ->shader(renderer->shaderManager.preprocess("core/voxel/skydisc.vert.glsl", Vertex,
                                                                           GLSLSource, simpleFormat))
                               ->format(simpleFormat)
                               ->blendFunc({SrcAlpha, OneMinusSrcAlpha, SrcAlpha, OneMinusSrcAlpha})
                               ->blend(true)
                               ->depth(false, true)
                               ->depthOp(Greater)
                               ->buildN();

    sunPipeline =
        renderer->createPipeline()
            ->input(UniformBuffer)
            ->inputName("Camera")
            ->input(UniformBuffer)
            ->inputName("SunRiseData")
            ->input(ImageSampler)
            ->inputName("inTexture")
            ->output(cutoutTargetMS->target())
            ->samples(samples)
            ->shader(renderer->shaderManager.preprocess("core/voxel/sun.frag.glsl", Fragment, GLSLSource, simpleFormat))
            ->shader(renderer->shaderManager.preprocess("core/voxel/sun.vert.glsl", Vertex, GLSLSource, simpleFormat))
            ->format(simpleFormat)
            ->blendFunc({One, One, One, One})
            ->blend(true)
            ->depth(false, true)
            ->depthOp(Greater)
            ->buildN();

    moonPipeline =
        renderer->createPipeline()
            ->input(UniformBuffer)
            ->inputName("Camera")
            ->input(UniformBuffer)
            ->inputName("MoonData")
            ->input(ImageSampler)
            ->inputName("inTexture")
            ->output(cutoutTargetMS->target())
            ->samples(samples)
            ->shader(
                renderer->shaderManager.preprocess("core/voxel/moon.frag.glsl", Fragment, GLSLSource, simpleFormat))
            ->shader(renderer->shaderManager.preprocess("core/voxel/moon.vert.glsl", Vertex, GLSLSource, simpleFormat))
            ->format(simpleFormat)
            ->blendFunc({SrcAlpha, One, SrcAlpha, One})
            ->blend(true)
            ->depth(false, true)
            ->depthOp(Greater)
            ->buildN();

    starPipeline =
        renderer->createPipeline()
            ->input(UniformBuffer)
            ->inputName("Camera")
            ->input(UniformBuffer)
            ->inputName("StarData")
            ->output(cutoutTargetMS->target())
            ->samples(samples)
            ->shader(renderer->shaderManager.preprocess("core/voxel/star.frag.glsl", Fragment, GLSLSource, starFormat))
            ->shader(renderer->shaderManager.preprocess("core/voxel/star.vert.glsl", Vertex, GLSLSource, starFormat))
            ->format(starFormat)
            ->blendFunc({SrcAlpha, OneMinusSrcAlpha, SrcAlpha, OneMinusSrcAlpha})
            ->blend(true)
            ->depth(false, true)
            ->depthOp(Greater)
            ->buildN();

    sunrisePipeline = renderer->createPipeline()
                          ->input(UniformBuffer)
                          ->inputName("Camera")
                          ->input(UniformBuffer)
                          ->inputName("SunRiseData")
                          ->output(cutoutTargetMS->target())
                          ->samples(samples)
                          ->primitiveType(TriangleFan)
                          ->shader(renderer->shaderManager.preprocess("core/voxel/sunrise.frag.glsl", Fragment,
                                                                      GLSLSource, simpleFormat))
                          ->shader(renderer->shaderManager.preprocess("core/voxel/sunrise.vert.glsl", Vertex,
                                                                      GLSLSource, simpleFormat))
                          ->format(simpleFormat)
                          ->blendFunc({SrcAlpha, OneMinusSrcAlpha, SrcAlpha, OneMinusSrcAlpha})
                          ->blend(true)
                          ->depth(false, true)
                          ->depthOp(Greater)
                          ->buildN();

    cloudPipeline = renderer->createPipeline()
                        ->input(UniformBuffer)
                        ->inputName("Camera")
                        ->input(UniformBuffer)
                        ->inputName("CloudData")
                        ->input(UniformBuffer)
                        ->inputName("FogData")
                        ->output(cloudTargetMS->target())
                        ->samples(samples)
                        ->shader(renderer->shaderManager.preprocess("core/voxel/voxelcloud.frag.glsl", Fragment,
                                                                    GLSLSource, cloudFormat))
                        ->shader(renderer->shaderManager.preprocess("core/voxel/voxelcloud.vert.glsl", Vertex,
                                                                    GLSLSource, cloudFormat))
                        ->format(cloudFormat)
                        ->blendFunc({One, Zero, One, Zero})
                        ->blendFunc({OneMinusSrcAlpha, Zero, OneMinusSrcAlpha, Zero})
                        ->blend(true)
                        ->depth(true, true)
                        ->depthOp(LessOrEqual)
                        ->buildN();

    cloudComposePipeline =
        renderer->createPipeline()
            ->input(ImageSampler)
            ->inputName("inTexture")
            ->input(ImageSampler)
            ->inputName("inTextureReveal")
            ->output(translucentTargetMS->target())
            ->samples(samples)
            ->shader(
                renderer->shaderManager.preprocess("core/voxel/cloud.frag.glsl", Fragment, GLSLSource, simpleFormat))
            ->shader(renderer->shaderManager.preprocess("core/voxel/cloud.vert.glsl", Vertex, GLSLSource, simpleFormat))
            ->format(simpleFormat)
            ->blendFunc({One, One, One, One})
            ->blendFunc({Zero, SrcAlpha, Zero, SrcAlpha})
            ->blend(true)
            ->depth(true, false)
            ->depthOp(Always)
            ->buildN();

    lightmapPipeline = renderer->createPipeline()
                           ->input(UniformBuffer)
                           ->inputName("LightmapInfo")
                           ->output(lightmap->target())
                           ->samples(1)
                           ->shader(renderer->shaderManager.preprocess("core/voxel/lightmap.frag.glsl", Fragment,
                                                                       GLSLSource, simpleFormat))
                           ->shader(renderer->shaderManager.preprocess("core/voxel/lightmap.vert.glsl", Vertex,
                                                                       GLSLSource, simpleFormat))
                           ->format(simpleFormat)
                           ->blendFunc({One, One, One, One})
                           ->blend(false)
                           ->depth(false, true)
                           ->buildN();

    skyPipeline =
        renderer->createPipeline()
            ->input(UniformBuffer)
            ->inputName("SkyDiscData")
            ->output(cutoutTargetMS->target())
            ->samples(samples)
            ->shader(renderer->shaderManager.preprocess("core/voxel/sky.frag.glsl", Fragment, GLSLSource, simpleFormat))
            ->shader(renderer->shaderManager.preprocess("core/voxel/sky.vert.glsl", Vertex, GLSLSource, simpleFormat))
            ->format(simpleFormat)
            ->blendFunc({One, One, One, One})
            ->blend(false)
            ->depth(false, true)
            ->buildN();

    composePipeline = renderer->createPipeline()
                          ->input(ImageSampler)
                          ->inputName("inTextureCutout")
                          ->input(ImageSampler)
                          ->inputName("inTextureTranslucent")
                          ->input(ImageSampler)
                          ->inputName("inTextureTranslucentReveal")
                          ->output(resolveTarget)
                          ->samples(1)
                          ->shader(renderer->shaderManager.preprocess("core/voxel/voxelcompose.frag.glsl", Fragment,
                                                                      GLSLSource, simpleFormat))
                          ->shader(renderer->shaderManager.preprocess("core/voxel/voxelcompose.vert.glsl", Vertex,
                                                                      GLSLSource, simpleFormat))
                          ->format(simpleFormat)
                          ->blendFunc({One, One, One, One})
                          ->blend(false)
                          ->depth(false, false)
                          ->buildN();

    entityPipeline = renderer->createPipeline()
                         ->input(UniformBuffer)
                         ->inputName("Camera")
                         ->input(UniformTexelBuffer)
                         ->inputName("inEntityMetadata")
                         ->input(ImageSampler)
                         ->inputName("inTexture")
                         ->output(cutoutTargetMS->target())
                         ->samples(samples)
                         ->setCullMode(renderer::common::Back)
                         ->setFrontClockwise(true)
                         ->shader(renderer->shaderManager.preprocess("core/voxel/voxelentity.frag.glsl", Fragment,
                                                                     GLSLSource, voxelEntityFormat))
                         ->shader(renderer->shaderManager.preprocess("core/voxel/voxelentity.vert.glsl", Vertex,
                                                                     GLSLSource, voxelEntityFormat))
                         ->format(voxelEntityFormat)
                         ->blendFunc({SrcAlpha, OneMinusSrcAlpha, SrcAlpha, OneMinusSrcAlpha})
                         ->blend(true)
                         ->depth(true, true)
                         ->depthOp(LessOrEqual)
                         ->buildN();

    voxelLayer = new OMVoxelLayer<OMVoxel>(renderer, "voxel.opaque");
    voxelComplexLayer = new OMVoxelLayer<OMVoxelComplex>(renderer, "voxel.complex");
    voxelTranslucentLayer = new OMVoxelLayer<OMVoxel>(renderer, "voxel.translucent");
    voxelTranslucentComplexLayer = new OMVoxelLayer<OMVoxelComplex>(renderer, "voxel.translucent.complex");
    voxelFluidLayer = new OMVoxelLayer<OMVoxelFluid>(renderer, "voxel.fluid");
    voxelTranslucentFluidLayer = new OMVoxelLayer<OMVoxelFluid>(renderer, "voxel.translucent.fluid");

    chunkMetadataBuffer = OMRendererBufferRef(renderer, "voxel.chunkMetadata");
    renderer->registerBuffer(chunkMetadataBuffer.getTag(), UniformTexel, sizeof(glm::vec4));
    chunkMetadataBuffer->format = basics::Vec4f;

    entityMetadataBuffer = OMRendererBufferRef(renderer, "voxel.entityMetadataBuffer");
    renderer->registerBuffer(entityMetadataBuffer.getTag(), UniformTexel, sizeof(glm::vec4));
    entityMetadataBuffer->format = basics::Vec4f;

    debugOffsetBuffer = OMRendererBufferRef(renderer, "voxel.debugOffset");
    // Two expanded wireframe boxes: 12 edges * 6 vertices * 2 vec4 attributes.
    renderer->registerBuffer(debugOffsetBuffer.getTag(), VertexData, 2 * 12 * 6 * 2 * sizeof(glm::vec4));
    debugData = OMRendererBufferRef(renderer, "voxel.debugData");
    renderer->registerBuffer(debugData.getTag(), Uniform, sizeof(glm::vec4));
    resources(debugPipeline)->bindInput(1, debugData);
    skydisc = OMRendererBufferRef(renderer, "voxel.skydisc");
    renderer->registerBuffer(skydisc.getTag(), Uniform, sizeof(OMVoxelSkyDisc));
    lowSkydisc = OMRendererBufferRef(renderer, "voxel.skydisc.lower");
    renderer->registerBuffer(lowSkydisc.getTag(), Uniform, sizeof(OMVoxelSkyDisc));
    fogdata = OMRendererBufferRef(renderer, "voxel.fog");
    renderer->registerBuffer(fogdata.getTag(), Uniform, sizeof(float) * 5);
    cloudFogdata = OMRendererBufferRef(renderer, "voxel.cloud.fog");
    renderer->registerBuffer(cloudFogdata.getTag(), Uniform, sizeof(float) * 5);
    sunrise = OMRendererBufferRef(renderer, "voxel.sunrise");
    renderer->registerBuffer(sunrise.getTag(), Uniform, sizeof(OMVoxelSunrise));
    moonData = OMRendererBufferRef(renderer, "voxel.moon");
    renderer->registerBuffer(moonData.getTag(), Uniform, sizeof(OMVoxelMoon));
    cloudData = OMRendererBufferRef(renderer, "voxel.cloud");
    renderer->registerBuffer(cloudData.getTag(), Uniform, sizeof(OMVoxelCloud));

    {
        auto p = buildVoxelCloud();
        cloudBuffer = OMRendererBufferRef(renderer, "voxel.cloudMesh");
        renderer->registerBuffer(cloudBuffer.getTag(), InstanceData, sizeof(uint32_t) * p.size());
        cloudBuffer->updateData(p.data());
    }

    lightmapData = OMRendererBufferRef(renderer, "voxel.lightmapData");
    renderer->registerBuffer(lightmapData.getTag(), Uniform, sizeof(OMVoxelLightMap));

    textureAtlas = OMRendererTextureRef(renderer, texTag);
    textureAtlasSecondary = OMRendererTextureRef(renderer, texSecTag);
    textureAtlasPlain = OMRendererTextureRef(renderer, plainTexTag);

    std::mt19937 gen(1029);
    std::uniform_real_distribution<> distrib(0.0f, 1.0f);

    std::vector<float> starData = {};
    for (int i = 0; i < 16; ++i)
    {
        starData.push_back(distrib(gen));
    }
    starData.clear();

    for (int i = 0; i < 1500; i++)
    {
        auto x = (distrib(gen) * 2.0f) - 1.0f;
        auto y = (distrib(gen) * 2.0f) - 1.0f;
        auto z = (distrib(gen) * 2.0f) - 1.0f;

        float starSize = 0.15f + (distrib(gen) * 0.1f);

        float lengthSq = sqrt(x * x + y * y + z * z);
        if (lengthSq > 0.010000001f && lengthSq < 1.0f)
        {
            auto center = glm::normalize(glm::vec3(x, y, z)) * glm::vec3(100.0f);
            auto zrot = distrib(gen) * 3.1415927410125732 * 2.0;

            starData.emplace_back(center.x);
            starData.emplace_back(center.y);
            starData.emplace_back(center.z);
            starData.emplace_back(zrot);
            starData.emplace_back(starSize);
        }
    }
    starBuffer = OMRendererBufferRef(renderer, "voxel.star");
    renderer->registerBuffer(starBuffer.getTag(), InstanceData, starData.size() * sizeof(float));
    starBuffer->updateData(starData.data());

    starBaseData = OMRendererBufferRef(renderer, "voxel.starBase");
    renderer->registerBuffer(starBaseData.getTag(), Uniform, sizeof(float) * 2);

    for (const auto &pipe : {pipeline, complexPipeline, fluidPipeline, translucentPipeline, translucentComplexPipeline,
                             translucentFluidPipeline})
    {
        resources(pipe)->bindInput(1, chunkMetadataBuffer);
        resources(pipe)->bindInput(2, fogdata);
        resources(pipe)->bindInput(3, lightmap->colorTexture());
        resources(pipe)->bindInput(4, textureAtlas);
        resources(pipe)->bindInput(5, textureAtlasSecondary);
    }

    resources(skyDiscPipeline)->bindInput(1, skydisc);
    resources(lowerSkyDiscPipeline)->bindInput(1, lowSkydisc);
    resources(lightmapPipeline)->bindInput(0, lightmapData);
    resources(skyPipeline)->bindInput(0, skydisc);
    resources(sunrisePipeline)->bindInput(1, sunrise);
    resources(sunPipeline)->bindInput(1, sunrise);
    resources(sunPipeline)->bindInput(2, sunTex);
    resources(moonPipeline)->bindInput(1, moonData);
    resources(moonPipeline)->bindInput(2, moonTex);
    resources(starPipeline)->bindInput(1, starBaseData);
    resources(cloudPipeline)->bindInput(1, cloudData);
    resources(cloudPipeline)->bindInput(2, cloudFogdata);
    resources(entityPipeline)->bindInput(1, entityMetadataBuffer);
    resources(entityPipeline)->bindInput(2, textureAtlasPlain);
}
auto OMVoxelManager::resources(OMRendererPipeline *pipeline) -> OMRendererResourceSet *
{
    auto it = pipelineResources.find(pipeline);

    if (it == pipelineResources.end())
    {
        auto *set = pipeline->createResourceSet();
        pipelineResources.emplace(pipeline, set);
        return set;
    }

    return it->second;
}

OMVoxelManager::~OMVoxelManager()
{
    for (auto &p : pipelineResources)
    {
        delete p.second;
    }
    pipelineResources.clear();

    delete skyPipeline;
    delete lightmap;
    delete lightmapPipeline;
    delete compilerPool;
    delete voxelLayer;
    delete voxelComplexLayer;
    delete voxelTranslucentLayer;
    delete voxelTranslucentComplexLayer;
    delete voxelFluidLayer;
    delete voxelTranslucentFluidLayer;
    delete pipeline;
    delete complexPipeline;
    delete fluidPipeline;
    delete translucentPipeline;
    delete translucentComplexPipeline;
    delete translucentFluidPipeline;
    delete debugPipeline;
    delete composePipeline;
    delete translucentTargetMS;
    delete cutoutTargetMS;
    delete cloudTargetMS;
    delete cutoutTarget;
    delete translucentTarget;
    delete cloudTarget;
    delete skyDiscPipeline;
    delete lowerSkyDiscPipeline;
    delete sunrisePipeline;
    delete sunPipeline;
    delete moonPipeline;
    delete starPipeline;
    delete cloudPipeline;
    delete cloudComposePipeline;
    delete entityPipeline;
}

auto OMVoxelManager::fetchLayerState() -> std::array<std::tuple<uint32_t, uint32_t, uint32_t>, 6>
{
    return {{
        {voxelLayer->buf()->usedSize(), voxelLayer->buf()->totalSize, voxelLayer->buf()->blockCount()},
        {voxelComplexLayer->buf()->usedSize(), voxelComplexLayer->buf()->totalSize,
         voxelComplexLayer->buf()->blockCount()},
        {voxelFluidLayer->buf()->usedSize(), voxelFluidLayer->buf()->totalSize, voxelFluidLayer->buf()->blockCount()},
        {voxelTranslucentLayer->buf()->usedSize(), voxelTranslucentLayer->buf()->totalSize,
         voxelTranslucentLayer->buf()->blockCount()},
        {voxelTranslucentComplexLayer->buf()->usedSize(), voxelTranslucentComplexLayer->buf()->totalSize,
         voxelTranslucentComplexLayer->buf()->blockCount()},
        {voxelTranslucentFluidLayer->buf()->usedSize(), voxelTranslucentFluidLayer->buf()->totalSize,
         voxelTranslucentFluidLayer->buf()->blockCount()},
    }};
}

// Draw/re-record granularity: 1MB
auto OMVoxelManager::hashLayerState() -> std::array<uint32_t, 12>
{
    // Hash the instance byte count rounded up to 1MB: usedSize changes every frame while chunks upload,
    // so using it directly would re-record every frame. After rounding, only crossing a 1MB boundary (or a capacity
    // change) re-records, and draws submit the rounded count too; extra instances are zeroed data rejected by the
    // vertex shader.
    return {
        roundedLayerBytes(voxelLayer->buf()->usedSize()),
        voxelLayer->buf()->totalSize,
        roundedLayerBytes(voxelComplexLayer->buf()->usedSize()),
        voxelComplexLayer->buf()->totalSize,
        roundedLayerBytes(voxelFluidLayer->buf()->usedSize()),
        voxelFluidLayer->buf()->totalSize,
        roundedLayerBytes(voxelTranslucentLayer->buf()->usedSize()),
        voxelTranslucentLayer->buf()->totalSize,
        roundedLayerBytes(voxelTranslucentComplexLayer->buf()->usedSize()),
        voxelTranslucentComplexLayer->buf()->totalSize,
        roundedLayerBytes(voxelTranslucentFluidLayer->buf()->usedSize()),
        voxelTranslucentFluidLayer->buf()->totalSize,
    };
}

auto OMVoxelManager::fetchCompilerQueueSize() -> uint64_t
{
    return compilerPool ? compilerPool->pendingCount() : 0;
}

auto OMVoxelManager::fetchCompilerWorkerStats() -> std::pair<uint32_t, uint32_t>
{
    return compilerPool ? compilerPool->workerStats() : std::pair<uint32_t, uint32_t>{0, 0};
}

auto OMVoxelManager::fetchCompiledChunkCount() -> uint64_t
{
    return compilerPool ? compilerPool->compiledChunkCount() : 0;
}

auto OMVoxelManager::fetchChunkState() -> std::pair<uint32_t, uint32_t>
{
    uint32_t total = 0, nonfree = 0;
    chunkManager->withChunks([&](std::vector<std::shared_ptr<world::OMChunk<16>>> &chunks) -> void {
        for (const auto &c : chunks)
        {
            if (!c)
            {
                continue;
            }
            ++total;
            if (c->visible)
            {
                ++nonfree;
            }
        }
    });
    return {total, nonfree};
}

auto OMVoxelManager::submit(OMRendererTask *task, OMRendererTempTarget *resolveTarget, bool r) -> OMRendererTask *
{
    const auto collectUsage = [&](auto *layer, size_t index, uint64_t faceSize) {
        if (!layer)
        {
            return;
        }
        auto *buf = layer->buf();
        const uint64_t usedBytes = buf->usedSize();
        const uint64_t processedFaces = faceSize > 0 ? usedBytes / faceSize : 0;
        const uint64_t emptyBytes = buf->freeBytesBefore(usedBytes);
        const uint64_t extraFaces = faceSize > 0 ? emptyBytes / faceSize : 0;
        layerStats.layers[index].processedFaces = processedFaces;
        layerStats.layers[index].extraFaces = extraFaces;
        layerStats.layers[index].extraRatio =
            processedFaces > 0 ? static_cast<double>(extraFaces) / processedFaces : 0.0;
    };

    collectUsage(voxelLayer, 0, sizeof(OMVoxel));
    collectUsage(voxelComplexLayer, 1, sizeof(OMVoxelComplex));
    collectUsage(voxelFluidLayer, 2, sizeof(OMVoxelFluid));
    collectUsage(voxelTranslucentLayer, 3, sizeof(OMVoxel));
    collectUsage(voxelTranslucentComplexLayer, 4, sizeof(OMVoxelComplex));
    collectUsage(voxelTranslucentFluidLayer, 5, sizeof(OMVoxelFluid));

    if (r)
    {
        cutoutTargetMS->setStoreDepth(true);
        cutoutTargetMS->construct(renderer->getExtent(), samples);
        translucentTargetMS->setClearDepth(false);
        translucentTargetMS->constructWithDepth(cutoutTargetMS->depthTexTag(), renderer->getExtent(), samples, true);
        cutoutTarget->construct(renderer->getExtent());
        translucentTarget->construct(renderer->getExtent(), 1, true);
        cloudTargetMS->setClearDepth(true);
        cloudTargetMS->construct(renderer->getExtent(), samples);
        cloudTarget->construct(renderer->getExtent());
        resources(composePipeline)->bindInput(0, (samples == 1 ? cutoutTargetMS : cutoutTarget)->colorTexture());
        resources(composePipeline)
            ->bindInput(1, (samples == 1 ? translucentTargetMS : translucentTarget)->colorTexture());
        resources(composePipeline)
            ->bindInput(2, (samples == 1 ? translucentTargetMS : translucentTarget)->additionalTex(0));
        resources(cloudComposePipeline)->bindInput(0, (samples == 1 ? cloudTargetMS : cloudTarget)->colorTexture());
        resources(cloudComposePipeline)->bindInput(1, (samples == 1 ? cloudTargetMS : cloudTarget)->additionalTex(0));
    }

    auto tsk =
        task->target(lightmap->target())
            ->beginDebugTag("environment")
            ->pipeline(lightmapPipeline)
            ->resourceSet(resources(lightmapPipeline))
            ->drawN(6)
            ->clearColor({0.0f, 0.0f, 0.0f, 0.0f})
            ->clearDepth(1.0f)
            ->target(cutoutTargetMS->target())
            ->pipeline(skyPipeline)
            ->resourceSet(resources(skyPipeline))
            ->drawN(6)
            ->pipeline(skyDiscPipeline)
            ->resourceSet(resources(skyDiscPipeline))
            ->drawN(10)
            ->pipeline(sunPipeline)
            ->resourceSet(resources(sunPipeline))
            ->drawN(6)
            ->pipeline(moonPipeline)
            ->resourceSet(resources(moonPipeline))
            ->drawN(6)
            ->pipeline(lowerSkyDiscPipeline)
            ->resourceSet(resources(lowerSkyDiscPipeline))
            ->drawN(10)
            ->pipeline(sunrisePipeline)
            ->resourceSet(resources(sunrisePipeline))
            ->drawN(18)
            ->pipeline(starPipeline)
            ->resourceSet(resources(starPipeline))
            ->vertexBuffer({starBuffer})
            ->drawInstanceN(6, starBuffer->length / sizeof(float) / 5)
            ->endDebugTag()
            ->beginDebugTag("cutout/opaque chunks")
            ->pipeline(pipeline)
            ->resourceSet(resources(pipeline))
            ->vertexBuffer({voxelLayer->buf()->buffer()})
            ->drawInstanceN(6, roundedInstanceCount(voxelLayer->buf()->usedSize(), sizeof(OMVoxel)))
            ->pipeline(complexPipeline)
            ->resourceSet(resources(complexPipeline))
            ->vertexBuffer({voxelComplexLayer->buf()->buffer()})
            ->drawInstanceN(6, roundedInstanceCount(voxelComplexLayer->buf()->usedSize(), sizeof(OMVoxelComplex)))
            ->pipeline(fluidPipeline)
            ->resourceSet(resources(fluidPipeline))
            ->vertexBuffer({voxelFluidLayer->buf()->buffer()})
            ->drawInstanceN(6, roundedInstanceCount(voxelFluidLayer->buf()->usedSize(), sizeof(OMVoxelFluid)))
            ->pipeline(entityPipeline)
            ->resourceSet(resources(entityPipeline))
            ->drawInstanceN(36, 1)
            ->pipeline(debugPipeline)
            ->resourceSet(resources(debugPipeline))
            ->vertexBuffer({debugOffsetBuffer})
            ->drawN(debugWireVertexCount)
            ->endDebugTag();

    if (samples != 1)
    {
        tsk->resolve(cutoutTarget->target());
    }

    tsk->copyDepth(cutoutTargetMS->target(), cloudTargetMS->target());

    tsk->beginDebugTag("clouds")
        ->clearColor(glm::vec4(0.0), 0)
        ->clearColor(glm::vec4(1.0), 1)
        ->target(cloudTargetMS->target())
        ->pipeline(cloudPipeline)
        ->resourceSet(resources(cloudPipeline))
        ->vertexBuffer({cloudBuffer})
        ->drawInstanceN(36, cloudBuffer->length / sizeof(uint32_t))
        ->endDebugTag();

    if (samples != 1)
    {
        tsk->resolve(cloudTarget->target());
    }

    tsk->beginDebugTag("translucent chunks")
        ->clearColor(glm::vec4(0.0), 0)
        ->clearColor(glm::vec4(1.0), 1)
        ->target(translucentTargetMS->target())
        ->pipeline(cloudComposePipeline)
        ->resourceSet(resources(cloudComposePipeline))
        ->drawN(6)
        ->pipeline(translucentFluidPipeline)
        ->resourceSet(resources(translucentFluidPipeline))
        ->vertexBuffer({voxelTranslucentFluidLayer->buf()->buffer()})
        ->drawInstanceN(6, roundedInstanceCount(voxelTranslucentFluidLayer->buf()->usedSize(), sizeof(OMVoxelFluid)))
        ->pipeline(translucentPipeline)
        ->resourceSet(resources(translucentPipeline))
        ->vertexBuffer({voxelTranslucentLayer->buf()->buffer()})
        ->drawInstanceN(6, roundedInstanceCount(voxelTranslucentLayer->buf()->usedSize(), sizeof(OMVoxel)))
        ->pipeline(translucentComplexPipeline)
        ->resourceSet(resources(translucentComplexPipeline))
        ->vertexBuffer({voxelTranslucentComplexLayer->buf()->buffer()})
        ->drawInstanceN(6,
                        roundedInstanceCount(voxelTranslucentComplexLayer->buf()->usedSize(), sizeof(OMVoxelComplex)))
        ->endDebugTag();

    if (samples != 1)
    {
        tsk->resolve(translucentTarget->target());
    }
    return tsk->removeClearColor(1)
        ->target(resolveTarget->target())
        ->pipeline(composePipeline)
        ->resourceSet(resources(composePipeline))
        ->drawN(6);
}

void OMVoxelManager::bindCameraBuffer(OMRendererBuffer *cameraBuffer)
{
    resources(pipeline)->bindInput(0, cameraBuffer);
    resources(debugPipeline)->bindInput(0, cameraBuffer);
    resources(complexPipeline)->bindInput(0, cameraBuffer);
    resources(fluidPipeline)->bindInput(0, cameraBuffer);
    resources(translucentPipeline)->bindInput(0, cameraBuffer);
    resources(translucentComplexPipeline)->bindInput(0, cameraBuffer);
    resources(translucentFluidPipeline)->bindInput(0, cameraBuffer);
    resources(skyDiscPipeline)->bindInput(0, cameraBuffer);
    resources(lowerSkyDiscPipeline)->bindInput(0, cameraBuffer);
    resources(sunrisePipeline)->bindInput(0, cameraBuffer);
    resources(sunPipeline)->bindInput(0, cameraBuffer);
    resources(moonPipeline)->bindInput(0, cameraBuffer);
    resources(starPipeline)->bindInput(0, cameraBuffer);
    resources(cloudPipeline)->bindInput(0, cameraBuffer);
    resources(entityPipeline)->bindInput(0, cameraBuffer);
}
} // namespace openminecraft::renderer::common::wrap::voxel
