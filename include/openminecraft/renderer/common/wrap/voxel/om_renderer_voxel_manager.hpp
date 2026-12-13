#ifndef OM_RENDERER_VOXEL_MANAGER_HPP
#define OM_RENDERER_VOXEL_MANAGER_HPP

#include "openminecraft/renderer/common/basics/om_camera.hpp"
#include "openminecraft/renderer/common/om_renderer_object_ref.hpp"
#include "openminecraft/renderer/common/wrap/om_renderer_temptarget.hpp"
#include "openminecraft/renderer/common/wrap/voxel/om_renderer_voxel_compiler_pool.hpp"
#include "openminecraft/renderer/common/wrap/voxel/om_renderer_voxel_objects.hpp"
#include "openminecraft/renderer/common/om_renderer_resource_set.hpp"
#include "openminecraft/util/om_util_ticker.hpp"
#include <string>
#include <unordered_map>

namespace openminecraft::renderer::common::wrap::voxel
{
struct OMVoxelAimResult
{
    bool hit = false;
    int64_t chunkX = 0, chunkY = 0, chunkZ = 0;
    int localX = 0, localY = 0, localZ = 0;
    uint32_t blockStateId = 0;
    std::string blockName;
    std::string blockState;
    // Coordinates relative to the selected block origin.
    glm::vec3 hitPoint = {};
};

class OMVoxelManager
{
  public:
    OMVoxelManager(OMRenderer *renderer, OMRendererRenderTarget *, const std::string &texTag,
                   const std::string &texSecTag, const std::string &plainTexTag,
                   std::shared_ptr<world::OMChunkManager<16>>, std::function<void(bool)>, OMVoxelHandler *,
                   std::function<uint32_t(uint32_t, uint64_t, uint64_t, uint64_t, int, int, int)>,
                   OMVoxelColorManager *, const std::string &sunTag, const std::string &moonTag,
                   const std::string &cloudTag, std::vector<bool>, std::shared_ptr<OMChunkPaletteProvider>,
                   int renderDistance = 9, uint32_t airId = 0);
    ~OMVoxelManager();

    auto submit(OMRendererTask *, OMRendererTempTarget *, bool = true) -> OMRendererTask *;
    auto update(basics::OMCamera &camera, util::OMTicker &ticker) -> void;
    auto fetchCompilerQueueSize() -> uint64_t;
    auto fetchCompilerWorkerStats() -> std::pair<uint32_t, uint32_t>;
    auto fetchCompiledChunkCount() -> uint64_t;
    auto fetchLayerStats() const -> OMVoxelLayerStats
    {
        return layerStats;
    }

    auto updateColor() -> void;
    auto calcActualFogColor() -> glm::vec3;
    // Fog range clamped to the render distance so the unloaded world edge fades out instead of showing a cut.
    auto effectiveFogRange() const -> glm::vec2;
    void bindCameraBuffer(OMRendererBuffer *);
    auto buildVoxelCloud() -> std::vector<uint32_t>;
    auto hashLayerState() -> std::array<uint32_t, 12>;
    auto fetchLayerState() -> std::array<std::tuple<uint32_t, uint32_t, uint32_t>, 6>;
    auto fetchChunkState() -> std::pair<uint32_t, uint32_t>;
    void updateCameraAim(basics::OMCamera &camera);
    void updateDebugBoxes(basics::OMCamera &camera);

    auto fetchCameraAim() const -> const OMVoxelAimResult &
    {
        return cameraAim;
    }

    OMRendererTempTarget *translucentTargetMS, *translucentTarget;
    OMRendererTempTarget *cutoutTargetMS, *cutoutTarget;
    OMRendererTempTarget *cloudTargetMS, *cloudTarget;
    OMRendererPipeline *pipeline, *debugPipeline, *complexPipeline, *fluidPipeline;
    auto resources(OMRendererPipeline *pipeline) -> OMRendererResourceSet *;
    OMRendererPipeline *translucentPipeline, *translucentComplexPipeline, *translucentFluidPipeline;
    OMRendererPipeline *composePipeline;
    OMRendererPipeline *skyDiscPipeline;
    OMRendererPipeline *lowerSkyDiscPipeline;
    OMRendererPipeline *lightmapPipeline;
    OMRendererPipeline *skyPipeline;
    OMRendererPipeline *entityPipeline;
    OMRendererBufferRef chunkMetadataBuffer, debugOffsetBuffer, debugData, entityMetadataBuffer;
    OMRendererBufferRef skydisc;
    OMRendererBufferRef lowSkydisc;
    OMRendererBufferRef fogdata, cloudFogdata;
    OMRendererBufferRef lightmapData;
    OMRendererBufferRef moonData;
    OMRendererBufferRef cloudData;
    OMRendererTextureRef cloudTex;
    OMRendererTextureRef textureAtlas;
    OMRendererTextureRef textureAtlasSecondary;
    OMRendererTextureRef textureAtlasPlain;
    OMRendererTempTarget *lightmap;
    OMVoxelColorManager *colorManager;

    OMRendererBufferRef sunrise;
    OMRendererPipeline *sunrisePipeline;
    OMRendererPipeline *sunPipeline, *moonPipeline;

    OMRendererTextureRef sunTex, moonTex;
    OMRendererBufferRef starBuffer;
    OMRendererBufferRef starBaseData;
    OMRendererPipeline *starPipeline;

    OMRendererPipeline *cloudPipeline, *cloudComposePipeline;
    std::unordered_map<OMRendererPipeline *, OMRendererResourceSet *> pipelineResources;
    std::vector<bool> cloudStats;
    OMRendererBufferRef cloudBuffer;

    OMVoxelAimResult cameraAim;
    uint32_t debugWireVertexCount = 72;

  private:
    int samples = 1;
    OMVoxelHandler *voxelHandler;
    OMRenderer *renderer;
    std::function<void(bool)> recordTask;
    log::OMLogger logger;
    OMVoxelCompiler compiler;
    std::shared_ptr<OMChunkPaletteProvider> paletteProvider = nullptr;

    std::function<uint32_t(uint32_t, uint64_t, uint64_t, uint64_t, int, int, int)> modelFetcher;
    std::shared_ptr<world::OMChunkManager<16>> chunkManager;
    OMVoxelLayer<OMVoxel> *voxelLayer, *voxelTranslucentLayer;
    OMVoxelLayer<OMVoxelComplex> *voxelComplexLayer, *voxelTranslucentComplexLayer;
    OMVoxelLayer<OMVoxelFluid> *voxelFluidLayer, *voxelTranslucentFluidLayer;

    OMVoxelCompilerPool *compilerPool;

    glm::vec3 skyFogColor = glm::vec3(1.0f);
    glm::vec3 fluidFogColor = glm::vec3(1.0f);
    glm::vec3 cameraForward = glm::vec3(0.0f, 0.0f, 1.0f);
    int renderDistance = 8;
    OMVoxelLayerStats layerStats = {};
    std::vector<bool> layerHasData;
    std::vector<bool> meshUploaded;
    bool meshRetryPending = false;
    std::vector<int> hidingChunks;
    std::vector<uint8_t> hidingFlag;
    // Chunk culling / rendering distance in 16-block chunks, configured by the application layer.
    int chunkRenderDistance = 9;

    std::vector<glm::vec4> chunkOffsetCache;
    // Geometry stays resident while a section is out of view. The offset is
    // moved to infinity instead, which the voxel vertex shaders use to reject
    // the instance before rasterization.
    bool offsetCacheDirty = false;

    std::array<int64_t, 3> lastCameraChunk = {INT64_MIN, INT64_MIN, INT64_MIN};
    glm::vec3 lastCameraLocal = glm::vec3{INFINITY};
    size_t lastOffsetCount = 0;
    bool offsetUploadedOnce = false;
    std::vector<uint16_t> hideFrames;
    static constexpr uint16_t unloadDelay = 90;

    float lastCameraYaw = INFINITY;
    float lastCameraPitch = INFINITY;
    uint64_t lastLoadVersion = 0;
    uint32_t pendingUnload = 0;
    bool cullingReady = false;
    std::vector<int> cullCandidates;

    std::vector<uint64_t> sectionVisibility;
    // Visibility prefetch cursor (rotates over cullCandidates, at most 48 per frame)
    size_t visFillCursor = 0;
    std::vector<uint8_t> bfsVisibleMask;
    uint64_t graphVersion = 0;
    uint64_t bfsGraphVersion = ~0ull;
    std::array<int64_t, 3> lastBfsSection = {INT64_MIN, INT64_MIN, INT64_MIN};
    std::chrono::steady_clock::time_point lastBfsTime = std::chrono::steady_clock::now();
    bool bfsValid = false;
    glm::vec2 lastExtent = glm::vec2(0.0f);

    void unloadChunk(int i);
    void updateFluidFog(basics::OMCamera &camera);
    auto queryBlockState(int64_t chunkX, int64_t chunkY, int64_t chunkZ, int x, int y, int z) -> uint32_t;
    void uploadFogData();

    uint32_t airBlockState = 0;
    bool fluidFogActive = false;
    glm::vec2 fluidFogRange = glm::vec2(0.0f);
};

} // namespace openminecraft::renderer::common::wrap::voxel

#endif
