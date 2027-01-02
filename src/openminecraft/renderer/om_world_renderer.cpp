#include "openminecraft-shell/renderer/om_world_renderer.hpp"
#include <cstdlib>

#include "glm/ext/matrix_float4x4.hpp"
#include "glm/ext/vector_float3.hpp"
#include "glm/fwd.hpp"
#include "openminecraft-shell/data/biome/om_biome_registry.hpp"
#include "openminecraft-shell/data/block/om_block.hpp"
#include "openminecraft-shell/data/block/om_block_registry.hpp"
#include "openminecraft-shell/data/block/om_blockstate_registry.hpp"
#include "openminecraft-shell/data/block/om_blockstate_resolver.hpp"
#include "openminecraft-shell/data/om_identifier.hpp"
#include "openminecraft-shell/data/om_model_precompiler.hpp"
#include "openminecraft-shell/data/om_textureatlas.hpp"
#include "openminecraft-shell/data/om_textureatlas_plain.hpp"
#include "openminecraft/renderer/common/animation/om_animation_easing.hpp"
#include "openminecraft/renderer/common/animation/om_animation_multitimeline.hpp"
#include "openminecraft/renderer/common/basics/om_camera.hpp"
#include "openminecraft/renderer/common/basics/om_vertex_format.hpp"
#include "openminecraft/renderer/common/om_renderer_buffer.hpp"
#include "openminecraft/renderer/common/om_renderer_handler.hpp"
#include "openminecraft/renderer/common/om_renderer_pipeline.hpp"
#include "openminecraft/renderer/common/om_renderer_shader.hpp"
#include "openminecraft/renderer/common/om_renderer_texture.hpp"
#include "openminecraft/renderer/common/wrap/om_renderer_temptarget.hpp"
#include "openminecraft/renderer/common/wrap/voxel/om_renderer_voxel_manager.hpp"
#include "openminecraft/specs/png/om_png.hpp"
#include "openminecraft/util/om_util_result.hpp"
#include "openminecraft/vfs/om_vfs_base.hpp"
#include "openminecraft/world/om_world_chunkmanager.hpp"

#include <array>
#include <chrono>
#include <glm/glm.hpp>
#include <memory>
#include <utility>
#include <vector>

using namespace openminecraft::renderer::common;

namespace openminecraft::shell::renderer
{
class OMWorldColorManager : public wrap::voxel::OMVoxelColorManager
{
  private:
    animation::OMAnimationMultiTimeline<24000, glm::vec3> fogColorTimeline =
        animation::OMAnimationMultiTimeline<24000, glm::vec3>()
            .timeline(animation::OMAnimationTimelineValue<24000, glm::vec3>().append(
                          0, glm::vec3(0.752941f, 0.847059f, 1.0f)),
                      animation::Add)
            .timeline(animation::OMAnimationTimelineValue<24000, glm::vec3>()
                          .append(133, glm::vec3(1.0f))
                          .append(11867, glm::vec3(1.0f))
                          .append(13670, glm::vec3(0.06f, 0.06f, 0.09f))
                          .append(22330, glm::vec3(0.06f, 0.06f, 0.09f)),
                      animation::Multiply);

    animation::OMAnimationMultiTimeline<24000, glm::vec3> skyColorTimeline =
        animation::OMAnimationMultiTimeline<24000, glm::vec3>()
            .timeline(animation::OMAnimationTimelineValue<24000, glm::vec3>().append(0, glm::vec3(0.4706, 0.6549, 1.0)),
                      animation::Add)
            .timeline(animation::OMAnimationTimelineValue<24000, glm::vec3>()
                          .append(133, glm::vec3(1.0f))
                          .append(11867, glm::vec3(1.0f))
                          .append(13670, glm::vec3(0.0f))
                          .append(22330, glm::vec3(0.0f)),
                      animation::Multiply);

    animation::OMAnimationMultiTimeline<24000, glm::vec4> colorColorTimeline =
        animation::OMAnimationMultiTimeline<24000, glm::vec4>()
            .timeline(
                animation::OMAnimationTimelineValue<24000, glm::vec4>().append(0, glm::vec4(1.0f, 1.0f, 1.0f, 0.8f)),
                animation::Add)
            .timeline(animation::OMAnimationTimelineValue<24000, glm::vec4>()
                          .append(133, glm::vec4(1.0f))
                          .append(11867, glm::vec4(1.0f))
                          .append(13670, glm::vec4(0.1f, 0.1f, 0.15f, 1.0f))
                          .append(22330, glm::vec4(0.1f, 0.1f, 0.15f, 1.0f)),
                      animation::Multiply);

    animation::OMAnimationMultiTimeline<24000, glm::vec3> skylightColorTimeline =
        animation::OMAnimationMultiTimeline<24000, glm::vec3>()
            .timeline(animation::OMAnimationTimelineValue<24000, glm::vec3>().append(0, glm::vec3(1.0)), animation::Add)
            .timeline(animation::OMAnimationTimelineValue<24000, glm::vec3>()
                          .append(133, glm::vec3(1.0f))
                          .append(11867, glm::vec3(1.0f))
                          .append(13670, glm::vec3(0.48f, 0.48f, 1.0f))
                          .append(22330, glm::vec3(0.48f, 0.48f, 1.0f)),
                      animation::Multiply);

    animation::OMAnimationTimelineValue<24000, float> sunAngle =
        animation::OMAnimationTimelineValue<24000, float>()
            .easing([](float a) { return animation::symmetricEaseBezier(a, 0.362f, 0.241f); })
            .append(6000, 360.0f)
            .append(6000, 0.0f);

    animation::OMAnimationTimelineValue<24000, float> moonAngle =
        animation::OMAnimationTimelineValue<24000, float>()
            .easing([](float a) { return animation::symmetricEaseBezier(a, 0.362f, 0.241f); })
            .append(6000, 540.0f)
            .append(6000, 180.0f);

    animation::OMAnimationTimelineValue<24000, float> skylightFactorTimeline =
        animation::OMAnimationTimelineValue<24000, float>()
            .append(133, 1.0f)
            .append(11867, 1.0f)
            .append(13670, 0.24f)
            .append(22330, 0.24f);

    animation::OMAnimationTimelineValue<24000, glm::vec4> sunRiseColor =
        animation::OMAnimationTimelineValue<24000, glm::vec4>()
            .append(71, glm::vec4(0.941176f, 0.639216f, 0.2f, 0.372549f))
            .append(310, glm::vec4(0.960784f, 0.729412f, 0.2f, 0.160784f))
            .append(565, glm::vec4(0.984314f, 0.831373f, 0.2f, 0.023529f))
            .append(730, glm::vec4(1.0f, 0.898039f, 0.2f, 0.0f))
            .append(11270, glm::vec4(1.0f, 0.898039f, 0.2f, 0.0f))
            .append(11397, glm::vec4(0.988235f, 0.847059f, 0.2f, 0.015686f))
            .append(11522, glm::vec4(0.976471f, 0.796078f, 0.2f, 0.058824f))
            .append(11690, glm::vec4(0.960784f, 0.729412f, 0.2f, 0.160784f))
            .append(11929, glm::vec4(0.941176f, 0.639216f, 0.2f, 0.372549f))
            .append(12243, glm::vec4(0.905882f, 0.529412f, 0.2f, 0.694118f))
            .append(12358, glm::vec4(0.894118f, 0.494118f, 0.2f, 0.8f))
            .append(12512, glm::vec4(0.878431f, 0.447059f, 0.2f, 0.913725f))
            .append(12613, glm::vec4(0.866667f, 0.419608f, 0.2f, 0.964706f))
            .append(12732, glm::vec4(0.854902f, 0.388235f, 0.2f, 0.996078f))
            .append(12841, glm::vec4(0.843137f, 0.360784f, 0.2f, 0.996078f))
            .append(13035, glm::vec4(0.823529f, 0.317647f, 0.2f, 0.925490f))
            .append(13252, glm::vec4(0.8f, 0.278431f, 0.2f, 0.756863f))
            .append(13775, glm::vec4(0.745098f, 0.215686f, 0.2f, 0.211765f))
            .append(13888, glm::vec4(0.733333f, 0.207843f, 0.2f, 0.121569f))
            .append(14039, glm::vec4(0.717647f, 0.2f, 0.2f, 0.035294f))
            .append(14192, glm::vec4(0.701961f, 0.2f, 0.2f, 0.0f))
            .append(21807, glm::vec4(0.698039f, 0.2f, 0.2f, 0.0f))
            .append(21961, glm::vec4(0.717647f, 0.2f, 0.2f, 0.035294f))
            .append(22112, glm::vec4(0.733333f, 0.207843f, 0.2f, 0.121569f))
            .append(22225, glm::vec4(0.745098f, 0.215686f, 0.2f, 0.211765f))
            .append(22748, glm::vec4(0.8f, 0.278431f, 0.2f, 0.756863f))
            .append(22965, glm::vec4(0.823529f, 0.317647f, 0.2f, 0.925490f))
            .append(23159, glm::vec4(0.843137f, 0.360784f, 0.2f, 0.996078f))
            .append(23272, glm::vec4(0.854902f, 0.388235f, 0.2f, 0.996078f))
            .append(23488, glm::vec4(0.878431f, 0.447059f, 0.2f, 0.913725f))
            .append(23642, glm::vec4(0.894118f, 0.494118f, 0.2f, 0.8f))
            .append(23757, glm::vec4(0.905882f, 0.529412f, 0.2f, 0.694118f));

  public:
    int tick = 0;
    auto updateGameTime(int t) -> void
    {
        tick = t % 24000;
        dirty = true;
    }
    auto getSkyDiscColor() -> glm::vec3 override
    {
        return skyColorTimeline[tick];
    }
    auto getSkyDiskRange() -> float override
    {
        return 256.0f;
    }
    auto getSkyDiskHeight() -> float override
    {
        return 16.0f;
    }
    auto getFogRange() -> glm::vec2 override
    {
        return {400, 300};
    }
    auto getBlockTint() -> glm::vec3 override
    {
        return {1.0, 0.85, 0.55};
    }
    auto getSkyLightColor() -> glm::vec3 override
    {
        return skylightColorTimeline[tick];
    }
    auto getAmbientColor() -> glm::vec3 override
    {
        return {0.04, 0.04, 0.04};
    }
    auto getNightVisionColor() -> glm::vec3 override
    {
        return {0.7, 0.7, 0.7};
    }
    auto getBlockFactor() -> float override
    {
        return 1.0f;
    }
    auto getSkyFactor() -> float override
    {
        return skylightFactorTimeline[tick];
    }
    auto getNightVisionFactor() -> float override
    {
        return 0.0f;
    }
    auto getDarknessScale() -> float override
    {
        return 0.0f;
    }
    auto getBossOverlayWorldDarkeningFactor() -> float override
    {
        return 0.0f;
    }
    auto getBrightnessFactor() -> float override
    {
        return 1.0f;
    }
    auto getFogColor() -> glm::vec3 override
    {
        return fogColorTimeline[tick];
    }
    auto getSunriseColor() -> glm::vec4 override
    {
        return sunRiseColor[tick];
    }
    auto getSunAngle() -> float override
    {
        return sunAngle[tick];
    }
    auto getMoonAngle() -> float override
    {
        return moonAngle[tick];
    }
    auto getMoonPhase() -> int override
    {
        return 5;
    }
    auto getStarOpacity() -> float override
    {
        return 0.2f;
    }
    auto getStarRotation() -> float override
    {
        return 0.0f;
    }
    auto getCloudColor() -> glm::vec4 override
    {
        return colorColorTimeline[tick];
    }
};
static OMWorldColorManager *colorManager = new OMWorldColorManager;

static auto convert(uint32_t rgb) -> glm::u8vec3
{
    return {rgb >> 16, rgb >> 8, rgb};
}
class OMWorldPaletteProvider : public wrap::voxel::OMChunkPaletteProvider
{
  public:
    OMWorldPaletteProvider(const std::array<glm::u8vec3, 256 * 256> &grass,
                           const std::array<glm::u8vec3, 256 * 256> &foliage,
                           const std::array<glm::u8vec3, 256 * 256> &dryFoliage)
        : grass(grass), foliage(foliage), dryFoliage(dryFoliage)
    {
    }

    // Water in waterlogged blocks must use the water color, otherwise it renders white
    auto fluidColor(const world::OMChunk<16> &chunk, int x, int y, int z, uint32_t blockState) -> glm::u8vec3 override
    {
        if (blockState < data::block::blockStateRegistry.idToRegistry.size())
        {
            const auto &state = data::block::blockStateRegistry.idToRegistry[blockState];

            if (state.state.properties.count("waterlogged") && state.state.properties.at("waterlogged") == "true")
            {
                const auto *biome = biomeFor(chunk, x, y, z);
                return convert(biome ? biome->waterColor : 0x3F76E4);
            }
        }

        return color(chunk, x, y, z, blockState, 0);
    }

    auto color(const world::OMChunk<16> &chunk, int x, int y, int z, uint32_t blockState, int tintIndex)
        -> glm::u8vec3 override
    {
        if (blockState >= data::block::blockStateRegistry.idToRegistry.size())
        {
            return {255, 255, 255};
        }

        const auto &c = data::block::blockStateRegistry.idToRegistry[blockState];
        const auto *biome = biomeFor(chunk, x, y, z);

        const float temperature = biome ? biome->temperature : 0.8f;
        const float downfall = biome ? biome->downfall : 0.4f;

        auto block = data::block::blockRegistry.getRegistry(c.block);
        auto source = data::block::None;

        switch (block.type)
        {
        case util::Ok:
            source = block.unwrap()->get()->colorSource;
        case util::Err:
            break;
        }

        switch (source)
        {
        default:
        case data::block::None:
            return {255, 255, 255};
        case data::block::BiomeGrass:
            return colormap(grass, temperature, downfall);
        case data::block::BiomeFoliage:
            return colormap(foliage, temperature, downfall);
        case data::block::BiomeDryFoliage:
            return colormap(dryFoliage, temperature, downfall);
        case data::block::BiomeWater:
            return convert(biome ? biome->waterColor : 0x3F76E4);
        }
    }

  private:
    static auto colormap(const std::array<glm::u8vec3, 256 * 256> &map, float temperature, float downfall)
        -> glm::u8vec3
    {
        const double humidity = static_cast<double>(temperature) * downfall;
        int x = static_cast<int>((1.0 - temperature) * 255.0);
        int y = static_cast<int>((1.0 - humidity) * 255.0);

        x = x < 0 ? 0 : (x > 255 ? 255 : x);
        y = y < 0 ? 0 : (y > 255 ? 255 : y);

        return map[y * 256 + x];
    }

    static auto biomeFor(const world::OMChunk<16> &, int x, int y, int z) -> data::biome::OMBiome *
    {
        auto biome = data::biome::biomeRegistry.getRegistry(data::OMIdentifier("minecraft:plains"));
        switch (biome.type)
        {
        case util::Ok:
            return biome.unwrap()->get();
        default:
        case util::Err:
            return nullptr;
        }
    }

    const std::array<glm::u8vec3, 256 * 256> &grass;
    const std::array<glm::u8vec3, 256 * 256> &foliage;
    const std::array<glm::u8vec3, 256 * 256> &dryFoliage;
};

OMWorldRenderer::OMWorldRenderer(OMRenderer *renderer, std::shared_ptr<basics::OMCamera> camera,
                                 std::shared_ptr<OMChunkManager<16>> chunkManager, int renderDistance)
    : OMRendererHandler(renderer), camera(std::move(camera)), logger("OMWorldRenderer", this), renderer(renderer)
{
    tag = "world";
    const auto airId0 = data::block::blockStateRegistry.id(data::block::makeBlockState("minecraft:air[]"));
    uint32_t airId = 0;
    switch (airId0.type)
    {
    case util::Ok:
        airId = airId0.unwrap();
        break;
    case util::Err:
        break;
    }

    format.nextGroup()->decideStruct();

    cameraBuffer = openminecraft::renderer::common::OMRendererBufferRef(renderer, "world.camera");
    renderer->registerBuffer(cameraBuffer.getTag(), Uniform,
                             sizeof(glm::mat4) + sizeof(glm::vec4) + 6 * sizeof(uint32_t) + 3 * sizeof(float));

    outputFrg = renderer->shaderManager.preprocess("core/bilt.frag.glsl", Fragment, GLSLSource, format);
    outputVtx = renderer->shaderManager.preprocess("core/bilt.vert.glsl", Vertex, GLSLSource, format);

    tempTarget = new wrap::OMRendererTempTarget(renderer, "world.temp");
    tempTarget->construct(renderer->getExtent());

    {
        auto rawfile = vfs::fsapi.fsRead("/external/assets/minecraft/textures/environment/celestial/sun.png");
        if (rawfile.type == util::Ok)
        {
            sunTex = openminecraft::renderer::common::OMRendererTextureRef(renderer, "world.sun");
            renderer->registerTexture(sunTex.getTag(), 32, 32, 0, Dim2, R8G8B8A8Srgb);
            specs::png::OMPngFile f;
            f.parseBase(rawfile.unwrap());
            sunTex->updateData(f.fetchData());
            sunTex->magFilter = Nearest;
            sunTex->minFilter = Nearest;
            sunTex->setupSampler();
        }
    }

    moonTex = openminecraft::renderer::common::OMRendererTextureRef(renderer, "world.moon");
    renderer->registerTexture(moonTex.getTag(), 32, 32, 8, 0, Dim2Array, R8G8B8A8Srgb);
    int i = 0;
    for (auto p : {"new_moon", "waxing_crescent", "first_quarter", "waxing_gibbous", "full_moon", "waning_gibbous",
                   "third_quarter", "waning_crescent"})
    {
        auto r =
            vfs::fsapi.fsRead(fmt::format("/external/assets/minecraft/textures/environment/celestial/moon/{}.png", p));
        if (r.type == util::Err)
        {
            continue;
        }
        specs::png::OMPngFile f;
        f.parseBase(r.unwrap());
        moonTex->updateData(f.fetchData(), i);
        ++i;
    }
    moonTex->magFilter = Nearest;
    moonTex->minFilter = Nearest;
    moonTex->setupSampler();

    specs::png::OMPngFile f2;
    {
        auto rawfile = vfs::fsapi.fsRead("/external/assets/minecraft/textures/environment/clouds.png");
        if (rawfile.type == util::Ok)
        {
            cloudTex = openminecraft::renderer::common::OMRendererTextureRef(renderer, "world.cloud");
            renderer->registerTexture(cloudTex.getTag(), 256, 256, 0, Dim2, R8G8B8A8Srgb);
            f2.parseBase(rawfile.unwrap());
            cloudTex->updateData(f2.fetchData());
            cloudTex->addressModeU = Repeat;
            cloudTex->addressModeV = Repeat;
            cloudTex->magFilter = Nearest;
            cloudTex->minFilter = Nearest;
            cloudTex->setupSampler();
        }
    }

    std::vector<bool> stats;
    for (int x = 0; x < 256; ++x)
    {
        for (int y = 0; y < 256; ++y)
        {
            stats.push_back(reinterpret_cast<uint8_t *>(f2.fetchData())[(y * 256 + x) * 4] >= 128);
        }
    }

    {
        auto loadColormap = [&](const char *name, std::array<glm::u8vec3, 256 * 256> &target) -> void {
            auto r = vfs::fsapi.fsRead(fmt::format("/external/assets/minecraft/textures/colormap/{}.png", name));
            if (r.type == util::Err)
            {
                return;
            }
            specs::png::OMPngFile f;
            f.parseBase(r.unwrap());

            if (f.getWidth() != 256 || f.getHeight() != 256)
            {
                logger.warn("[colormap] {} has unexpected size {}x{}", name, f.getWidth(), f.getHeight());
                return;
            }

            auto *pp = reinterpret_cast<uint8_t *>(f.fetchData());

            for (int y = 0; y < 256; ++y)
            {
                for (int x = 0; x < 256; ++x)
                {
                    const auto pixid = y * 256 + x;

                    target[pixid] = {pp[pixid * 4], pp[pixid * 4 + 1], pp[pixid * 4 + 2]};
                }
            }
        };

        loadColormap("dry_foliage", dryFoliageColor);
        loadColormap("foliage", foliageColor);
        loadColormap("grass", grassColor);
    }

    textureAtlas = new data::OMTextureAtlas("/external/assets", renderer);

    voxelHandler = new data::OMModelPrecompiler("/external/assets", textureAtlas);
    blockStateResolver = new data::block::OMBlockStateResolver("/external/assets", *voxelHandler);

    for (auto &p : data::block::blockRegistry.nameToId)
    {
        blockStateResolver->resolve(p.first);
    }

    for (auto &p : data::block::blockStateRegistry.nameToId)
    {
        auto reg = data::block::blockStateRegistry.getRegistry(p.first);
        switch (reg.type)
        {
        case util::Ok:
            blockStateResolver->buildModel(reg.unwrap()->block, reg.unwrap()->state);
        case util::Err:
            break;
        }
    }
    textureAtlas->build();

    textureAtlasPlain = new data::OMTextureAtlasPlain("/external/assets", renderer, 2048, 2048);
    textureAtlasPlain->addTexture(data::OMIdentifier("minecraft:entity/pig/pig_temperate"));
    textureAtlasPlain->addTexture(data::OMIdentifier("minecraft:entity/pig/pig_temperate_baby"));
    textureAtlasPlain->addTexture(data::OMIdentifier("minecraft:entity/pig/pig_cold"));
    textureAtlasPlain->addTexture(data::OMIdentifier("minecraft:entity/pig/pig_cold_baby"));
    textureAtlasPlain->addTexture(data::OMIdentifier("minecraft:entity/pig/pig_warm"));
    textureAtlasPlain->addTexture(data::OMIdentifier("minecraft:entity/pig/pig_warm_baby"));
    textureAtlasPlain->addTexture(data::OMIdentifier("minecraft:entity/bell/bell_body"));
    textureAtlasPlain->upload();

    colorManager->updateGameTime(12000);
    voxelManager = new wrap::voxel::OMVoxelManager(
        renderer, tempTarget->target(), textureAtlas->texture.getTag(), textureAtlas->textureSecondary.getTag(),
        textureAtlasPlain->texture.getTag(), chunkManager,
        [&](bool r) -> void {
            voxelRecordPending = true;
            voxelRecordResize = r;
        },
        this->voxelHandler,
        [&](uint32_t v, uint64_t cx, uint64_t cy, uint64_t cz, int x, int y, int z) -> uint32_t {
            // The compiler asks for the model of every non-air block. Most block
            // states have a single model variant, so cache the registry lookup and
            // model id per thread instead of resolving two unordered_maps per face.
            struct CachedModel
            {
                data::OMIdentifier block;
                data::block::OMBlockState state;
                size_t variants = 0;
                uint32_t model = 0;
            };
            thread_local std::unordered_map<uint32_t, CachedModel> modelCache;

            auto cacheIt = modelCache.find(v);
            if (cacheIt == modelCache.end())
            {
                const auto &reg = data::block::blockStateRegistry.idToRegistry[v];
                CachedModel entry{reg.block, reg.state};
                entry.variants = blockStateResolver->fetchModelVariantCount(reg.block, reg.state);
                entry.model = static_cast<uint32_t>(blockStateResolver->fetchModel(reg.block, reg.state, 0));
                cacheIt = modelCache.emplace(v, std::move(entry)).first;
            }

            if (cacheIt->second.variants <= 1)
            {
                return cacheIt->second.model;
            }

            uint64_t h = (cx * 16 + x) * 341873128712L + (cy * 16 + y) * 132897987541L + cz * 16 + z + 1L;
            h ^= h >> 16;
            return blockStateResolver->fetchModel(cacheIt->second.block, cacheIt->second.state, h);
        },
        colorManager, sunTex.getTag(), moonTex.getTag(), cloudTex.getTag(), stats,
        std::make_shared<OMWorldPaletteProvider>(grassColor, foliageColor, dryFoliageColor), renderDistance, airId);

    voxelManager->bindCameraBuffer(cameraBuffer);
}

void OMWorldRenderer::beforeFrame(openminecraft::util::OMTicker &ticker)
{
    util::OMTickerScope s(ticker, "world.beforeFrame.recordVoxel");
    if (voxelRecordPending)
    {
        voxelRecordPending = false;
        record(voxelRecordResize);
    }
}

void OMWorldRenderer::record(bool r)
{
    voxelManager->submit(renderer->fetchTask("voxel"), tempTarget, r)->finishN();
}

static int gameT = 12000;
static std::chrono::steady_clock::time_point tickTp = std::chrono::steady_clock::now();

auto OMWorldRenderer::getTick() -> int
{
    return gameT;
}

void OMWorldRenderer::afterFrame(openminecraft::util::OMTicker &ticker)
{
    {
        util::OMTickerScope s(ticker, "world.afterFrame.voxelUpdate");
        voxelManager->update(*camera, ticker);
    }

    {
        util::OMTickerScope s(ticker, "world.afterFrame.cameraUniform");
        struct CameraUniform
        {
            glm::mat4 viewProj;
            glm::vec4 nearFar;
            uint32_t posXHigh, posYHigh, posZHigh;
            uint32_t posXLow, posYLow, posZLow;
            float posXDiff, posYDiff, posZDiff;
        } cameraUniform = {camera->fetchProjMat() * camera->fetchViewMat(),
                           glm::vec4(basics::OMCamera::nearPlane, basics::OMCamera::farPlane, 0.0f, 0.0f),
                           static_cast<uint32_t>(camera->getPosRaw().chunkx >> 32),
                           static_cast<uint32_t>(camera->getPosRaw().chunky >> 32),
                           static_cast<uint32_t>(camera->getPosRaw().chunkz >> 32),
                           static_cast<uint32_t>(camera->getPosRaw().chunkx & 0xffffffff),
                           static_cast<uint32_t>(camera->getPosRaw().chunky & 0xffffffff),
                           static_cast<uint32_t>(camera->getPosRaw().chunkz & 0xffffffff),
                           camera->getPosRaw().localx,
                           camera->getPosRaw().localy,
                           camera->getPosRaw().localz};
        cameraBuffer->synced = true;
        cameraBuffer->updateData(&cameraUniform);
    }

    if (std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - tickTp).count() > 50)
    {
        util::OMTickerScope s(ticker, "world.afterFrame.animationTick");
        tickTp = std::chrono::steady_clock::now();
        textureAtlas->updateAnim();

        gameT += 1;
        gameT %= 24000;
        colorManager->updateGameTime(gameT);
    }
}

void OMWorldRenderer::submitTasks()
{
    auto siz = renderer->getExtent();
    tempTarget->construct(siz);

    renderer->createTask("voxel");

    record(true);
}
OMWorldRenderer::~OMWorldRenderer()
{
    delete voxelManager;
    delete blockStateResolver;
    delete textureAtlas;
    delete textureAtlasPlain;

    delete tempTarget;
    delete voxelHandler;
}
} // namespace openminecraft::shell::renderer
