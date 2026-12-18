#include "openminecraft/renderer/common/wrap/voxel/om_renderer_voxel_manager.hpp"
#include "openminecraft-shell/data/block/om_block_registry.hpp"
#include "openminecraft-shell/data/block/om_blockstate_registry.hpp"
#include "openminecraft/renderer/common/basics/om_camera.hpp"
#include "openminecraft/world/om_world_chunk.hpp"
#include "openminecraft/world/om_world_chunkmanager.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace openminecraft::renderer::common::wrap::voxel
{
auto srgbToLinear(const glm::vec3 &c) -> glm::vec3
{
    glm::vec3 lo = c / 12.92f;
    glm::vec3 hi = glm::pow((c + 0.055f) / 1.055f, glm::vec3(2.4f));
    glm::vec3 s = glm::step(glm::vec3(0.04045f), c);
    return glm::mix(lo, hi, s);
}

auto srgbToLinear(const glm::vec4 &cp) -> glm::vec4
{
    auto c = glm::vec3(cp.x, cp.y, cp.z);
    glm::vec3 lo = c / 12.92f;
    glm::vec3 hi = glm::pow((c + 0.055f) / 1.055f, glm::vec3(2.4f));
    glm::vec3 s = glm::step(glm::vec3(0.04045f), c);
    auto r = glm::mix(lo, hi, s);
    return {r.x, r.y, r.z, cp.w};
}

auto OMVoxelManager::effectiveFogRange() const -> glm::vec2
{
    const glm::vec2 base = colorManager->getFogRange();
    // Chunks stop being rendered at the render-distance bubble; make fog fully opaque at that distance so the
    // boundary (including chunks that are still being meshed) blends into the sky instead of showing a hole.
    const float edge = static_cast<float>(chunkRenderDistance) * 16.0f;
    return {std::min(base.x, edge), std::min(base.y, edge * 0.82f)};
}

auto OMVoxelManager::calcActualFogColor() -> glm::vec3
{
    glm::vec3 fogColor = colorManager->getFogColor();

    if (renderDistance >= 4)
    {
        const float sunAngle = glm::radians(colorManager->getSunAngle());

        const float sunX = std::sin(sunAngle) > 0.0f ? -1.0f : 1.0f;

        const float lookingAtSun = cameraForward.x * sunX;

        if (lookingAtSun > 0.0f)
        {
            const glm::vec4 sunrise = colorManager->getSunriseColor();
            const float alpha = sunrise.w;

            if (alpha > 0.0f)
            {
                const float t = std::min(lookingAtSun * alpha, 1.0f);
                fogColor = glm::mix(fogColor, glm::vec3(sunrise), t);
            }
        }
    }

    const glm::vec3 skyColor = colorManager->getSkyDiscColor();

    const float skyFogEnd = std::min(effectiveFogRange().y / 16.0f, static_cast<float>(renderDistance));

    float skyColorMix = std::clamp(skyFogEnd / 32.0f, 0.25f, 1.0f);
    skyColorMix = 1.0f - std::pow(skyColorMix, 0.25f);

    return glm::mix(fogColor, skyColor, skyColorMix);
}

auto OMVoxelManager::queryBlockState(int64_t chunkX, int64_t chunkY, int64_t chunkZ, int x, int y, int z) -> uint32_t
{
    // Standard accessor normalization, matching OMVoxelCompilerPool's externalAccessor:
    // step into the neighbouring chunk instead of relying on the camera chunk's fetch().
    while (x < 0)
    {
        x += 16;
        --chunkX;
    }
    while (x >= 16)
    {
        x -= 16;
        ++chunkX;
    }
    while (y < 0)
    {
        y += 16;
        --chunkY;
    }
    while (y >= 16)
    {
        y -= 16;
        ++chunkY;
    }
    while (z < 0)
    {
        z += 16;
        --chunkZ;
    }
    while (z >= 16)
    {
        z -= 16;
        ++chunkZ;
    }

    auto chunk = chunkManager->tryGetChunk(world::OMChunkIndex{chunkX, chunkY, chunkZ});

    if (!chunk)
    {
        return airBlockState;
    }

    return chunk->fetch(x, y, z);
}

auto OMVoxelManager::updateFluidFog(basics::OMCamera &camera) -> void
{
    fluidFogActive = false;

    const auto camPos = camera.getPosRaw();
    const int64_t cx = camPos.getChunkX();
    const int64_t cy = camPos.getChunkY();
    const int64_t cz = camPos.getChunkZ();
    const int lx = static_cast<int>(std::floor(camPos.getModX(16)));
    const int ly = static_cast<int>(std::floor(camPos.getY() - static_cast<float>(cy * 16)));
    const int lz = static_cast<int>(std::floor(camPos.getModZ(16)));

    const uint32_t state = queryBlockState(cx, cy, cz, lx, ly, lz);
    const int model = modelFetcher(state, cx, cy, cz, lx, ly, lz);

    if (!voxelHandler->queryFluid(model))
    {
        return;
    }

    fluidFogActive = true;

    if (voxelHandler->queryFluidLava(model))
    {
        fluidFogColor = glm::vec3(0.72f, 0.13f, 0.02f);
        // FogData.x is the fully fogged distance, .y is where fog starts.
        fluidFogRange = glm::vec2(4.0f, 0.25f);
    }
    else
    {
        // Restore the underwater fog: start just in front of the camera and
        // become fully opaque at render distance instead of using a negative
        // start distance (which made smoothstep undefined on some drivers).
        fluidFogColor = glm::vec3(0.025f, 0.11f, 0.22f);
        fluidFogRange = glm::vec2(18.0f, -8.0f);
    }
}

auto OMVoxelManager::uploadFogData() -> void
{
    const glm::vec2 range = fluidFogActive ? fluidFogRange : colorManager->getFogRange();

    const auto fg = srgbToLinear(fluidFogActive ? fluidFogColor : skyFogColor);

    std::array<float, 5> fogParams = {range.x, range.y, fg.r, fg.g, fg.b};
    fogdata->synced = true;
    fogdata->updateData(fogParams.data());

    std::array<float, 5> cloudFogParams = {range.x, range.y, fg.r, fg.g, fg.b};
    cloudFogdata->updateData(cloudFogParams.data());
}

auto OMVoxelManager::updateColor() -> void
{
    if (colorManager->isDirty())
    {
        OMVoxelSkyDisc disc = {srgbToLinear(colorManager->getSkyDiscColor()), colorManager->getSkyDiskRange(),
                               srgbToLinear(colorManager->getFogColor()), colorManager->getSkyDiskHeight()};
        skydisc->updateData(&disc);

        OMVoxelSkyDisc disc2 = {srgbToLinear(colorManager->getFogColor()), colorManager->getSkyDiskRange(),
                                srgbToLinear(colorManager->getFogColor()), -colorManager->getSkyDiskHeight()};
        lowSkydisc->updateData(&disc2);

        OMVoxelSunrise ris = {srgbToLinear(colorManager->getSunriseColor()), colorManager->getSunAngle()};
        sunrise->updateData(&ris);
        auto fg = srgbToLinear(fluidFogActive ? fluidFogColor : skyFogColor);
        const auto fogRange = effectiveFogRange();
        std::array<float, 5> fogParams = {fogRange.x, fogRange.y, fg.r, fg.g, fg.b};
        fogdata->updateData(fogParams.data());

        std::array<float, 5> cloudFogParams = {fogRange.x * 3, fogRange.y * 3, fg.r, fg.g, fg.b};
        cloudFogdata->updateData(cloudFogParams.data());
        OMVoxelMoon m = {colorManager->getMoonAngle(), colorManager->getMoonPhase()};
        moonData->updateData(&m);
        starBaseData->updateData(
            std::array<float, 2>{colorManager->getStarRotation(), colorManager->getStarOpacity()}.data());

        OMVoxelLightMap dayData = {colorManager->getSkyFactor(),
                                   colorManager->getBlockFactor(),
                                   colorManager->getNightVisionFactor(),
                                   colorManager->getDarknessScale(),
                                   colorManager->getBossOverlayWorldDarkeningFactor(),
                                   colorManager->getBrightnessFactor(),
                                   0,
                                   0,
                                   colorManager->getBlockTint(),
                                   0,
                                   colorManager->getSkyLightColor(),
                                   0,
                                   colorManager->getAmbientColor(),
                                   0,
                                   colorManager->getNightVisionColor()};
        lightmapData->updateData(&dayData);
        colorManager->solveDirty();
    }
}
auto OMVoxelManager::buildVoxelCloud() -> std::vector<uint32_t>
{
    auto ex = [&](uint8_t x, uint8_t y) -> bool { return cloudStats[static_cast<int>(y << 8) | x]; };
    std::vector<uint32_t> da;
    for (int x = 0; x <= 255; ++x)
    {
        for (int y = 0; y <= 255; ++y)
        {
            if (ex(x, y))
            {
                auto east = ex(x + 1, y);
                auto west = ex(x - 1, y);
                auto north = ex(x, y + 1);
                auto south = ex(x, y - 1);

                da.push_back(east << 20 | west << 19 | north << 18 | south << 17 | ((x & 0xff) << 8) | (y & 0xff));
            }
        }
    }
    return da;
}


} // namespace openminecraft::renderer::common::wrap::voxel
