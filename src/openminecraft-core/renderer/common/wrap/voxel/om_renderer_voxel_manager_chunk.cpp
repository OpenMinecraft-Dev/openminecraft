#include "glm/ext/matrix_transform.hpp"
#include "glm/ext/vector_float3.hpp"
#include "glm/fwd.hpp"
#include "glm/geometric.hpp"
#include "openminecraft-shell/data/block/om_block_registry.hpp"
#include "openminecraft-shell/data/block/om_blockstate_registry.hpp"
#include "openminecraft/renderer/common/basics/om_camera.hpp"
#include "openminecraft/renderer/common/om_renderer_task.hpp"
#include "openminecraft/renderer/common/wrap/voxel/om_renderer_voxel_manager.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <string>
#include <vector>
#include "openminecraft/world/om_world_chunk.hpp"
#include "openminecraft/world/om_world_chunkmanager.hpp"
#include <cstdio>

namespace openminecraft::renderer::common::wrap::voxel
{
namespace
{
struct Frustum
{
    std::array<glm::vec4, 6> planes;

    static auto fromMatrix(const glm::mat4 &clip) -> Frustum
    {
        Frustum f;
        glm::vec4 row1 = {clip[0][0], clip[1][0], clip[2][0], clip[3][0]};
        glm::vec4 row2 = {clip[0][1], clip[1][1], clip[2][1], clip[3][1]};
        glm::vec4 row3 = {clip[0][2], clip[1][2], clip[2][2], clip[3][2]};
        glm::vec4 row4 = {clip[0][3], clip[1][3], clip[2][3], clip[3][3]};

        f.planes[0] = row4 + row1;
        f.planes[1] = row4 - row1;
        f.planes[2] = row4 + row2;
        f.planes[3] = row4 - row2;
        f.planes[4] = row4 + row3;
        f.planes[5] = row4 - row3;

        for (auto &p : f.planes)
        {
            float len = glm::length(glm::vec3(p));
            p /= len;
        }
        return f;
    }

    [[nodiscard]] auto cubeVisible(std::array<glm::vec3, 8> verts) const -> bool
    {
        for (int i = 0; i < 6; i++)
        {
            bool allOutside = true;
            for (int j = 0; j < 8; j++)
            {
                if (glm::dot(glm::vec3(planes[i]), verts[j]) + planes[i].w > 0.0f)
                {
                    allOutside = false;
                    break;
                }
            }
            if (allOutside)
                return false;
        }
        return true;
    }
};

} // namespace

static float cloudTime = 0.0f;
static auto lastp = std::chrono::steady_clock::now();

auto srgbToLinear(const glm::vec3 &) -> glm::vec3;

void OMVoxelManager::unloadChunk(int i)
{
    const bool hadData = static_cast<size_t>(i) < layerHasData.size() && layerHasData[i];

    if (static_cast<size_t>(i) < sectionVisibility.size())
    {
        sectionVisibility[i] = 0;
        ++graphVersion;
    }

    if (static_cast<size_t>(i) < chunkOffsetCache.size())
    {
        if (chunkOffsetCache[i] != glm::vec4{INFINITY})
        {
            chunkOffsetCache[i] = glm::vec4{INFINITY};
            offsetCacheDirty = true;
        }
    }

    if (static_cast<size_t>(i) < layerHasData.size())
    {
        layerHasData[i] = false;
    }
    if (static_cast<size_t>(i) < meshUploaded.size())
    {
        meshUploaded[i] = false;
    }

    if (!hadData)
    {
        return;
    }

    std::vector<OMVoxel> m = {}, tm = {};
    std::vector<OMVoxelComplex> cm = {}, tcm = {};
    std::vector<OMVoxelFluid> fm = {}, tfm = {};
    voxelLayer->loadData(i, m, false);
    voxelComplexLayer->loadData(i, cm, false);
    voxelTranslucentLayer->loadData(i, tm, false);
    voxelTranslucentComplexLayer->loadData(i, tcm, false);
    voxelFluidLayer->loadData(i, fm, false);
    voxelTranslucentFluidLayer->loadData(i, tfm, false);
}

auto OMVoxelManager::update(basics::OMCamera &camera, util::OMTicker &ticker) -> void
{
    // BFS occlusion culling measured as a net loss (6~7ms main-thread spikes during rotation).
    constexpr bool bfsOcclusionEnabled = false;

    auto cameraPos = camera.getPosRaw();
    bool cameraMoved = false;
    {
        util::OMTickerScope aimScope(ticker, "voxel.update.aim");
        updateCameraAim(camera);
    }

    // Cloud data update
    {
        util::OMTickerScope cloudScope(ticker, "voxel.update.cameraCloud");

        const std::array<int64_t, 3> cameraChunk = {cameraPos.chunkx, cameraPos.chunky, cameraPos.chunkz};
        const glm::vec3 cameraLocal = {cameraPos.getModX(16), cameraPos.getY(), cameraPos.getModZ(16)};

        cameraMoved = !offsetUploadedOnce || cameraChunk != lastCameraChunk || cameraLocal != lastCameraLocal;

        lastCameraChunk = cameraChunk;
        lastCameraLocal = cameraLocal;

        auto cur = std::chrono::steady_clock::now();
        cloudTime += std::chrono::duration_cast<std::chrono::milliseconds>(cur - lastp).count() / 1000.0f * 3.0f;
        cloudTime = std::fmod(cloudTime, 256 * 12);
        lastp = cur;

        auto cloudc = colorManager->getCloudColor();

        cloudData->updateData(std::array<OMVoxelCloud, 1>{
            {{{cameraPos.getModX(256 * 12) + cloudTime, cameraPos.getY(), cameraPos.getModZ(256 * 12)},
              cloudc.a,
              srgbToLinear(glm::vec3(cloudc.r, cloudc.g, cloudc.b))}}}
                                  .data());
    }

    using Position = basics::OMPosition<16, int64_t, float>;
    // Update debug outline offsets. Each line edge is expanded into two screen-space
    // triangles; MoltenVK/Metal does not support lineWidth > 1.
    {
        const std::array<Position, 8> corners = {
            Position(cameraPos.chunkx, cameraPos.chunky, cameraPos.chunkz),
            Position(cameraPos.chunkx + 1, cameraPos.chunky, cameraPos.chunkz),
            Position(cameraPos.chunkx, cameraPos.chunky + 1, cameraPos.chunkz),
            Position(cameraPos.chunkx, cameraPos.chunky, cameraPos.chunkz + 1),
            Position(cameraPos.chunkx + 1, cameraPos.chunky + 1, cameraPos.chunkz),
            Position(cameraPos.chunkx + 1, cameraPos.chunky, cameraPos.chunkz + 1),
            Position(cameraPos.chunkx, cameraPos.chunky + 1, cameraPos.chunkz + 1),
            Position(cameraPos.chunkx + 1, cameraPos.chunky + 1, cameraPos.chunkz + 1),
        };

        const auto cameraEdges = std::array<glm::vec3, 2 * 12>{
            corners[0] - camera.getPosRaw(), corners[1] - camera.getPosRaw(), corners[0] - camera.getPosRaw(),
            corners[2] - camera.getPosRaw(), corners[0] - camera.getPosRaw(), corners[3] - camera.getPosRaw(),
            corners[7] - camera.getPosRaw(), corners[4] - camera.getPosRaw(), corners[7] - camera.getPosRaw(),
            corners[5] - camera.getPosRaw(), corners[7] - camera.getPosRaw(), corners[6] - camera.getPosRaw(),
            corners[1] - camera.getPosRaw(), corners[4] - camera.getPosRaw(), corners[1] - camera.getPosRaw(),
            corners[5] - camera.getPosRaw(), corners[2] - camera.getPosRaw(), corners[4] - camera.getPosRaw(),
            corners[2] - camera.getPosRaw(), corners[6] - camera.getPosRaw(), corners[3] - camera.getPosRaw(),
            corners[5] - camera.getPosRaw(), corners[3] - camera.getPosRaw(), corners[6] - camera.getPosRaw(),
        };

        std::array<glm::vec3, 2 * 12> blockEdges = {};
        if (cameraAim.hit)
        {
            const auto blockCorner = [&](int dx, int dy, int dz) -> glm::vec3 {
                return Position(cameraAim.chunkX, cameraAim.chunkY, cameraAim.chunkZ,
                                static_cast<float>(cameraAim.localX + dx), static_cast<float>(cameraAim.localY + dy),
                                static_cast<float>(cameraAim.localZ + dz)) -
                       camera.getPosRaw();
            };

            const auto b0 = blockCorner(0, 0, 0);
            const auto b1 = blockCorner(1, 0, 0);
            const auto b2 = blockCorner(0, 1, 0);
            const auto b3 = blockCorner(0, 0, 1);
            const auto b4 = blockCorner(1, 1, 0);
            const auto b5 = blockCorner(1, 0, 1);
            const auto b6 = blockCorner(0, 1, 1);
            const auto b7 = blockCorner(1, 1, 1);
            blockEdges = {b0, b1, b0, b2, b0, b3, b7, b4, b7, b5, b7, b6,
                          b1, b4, b1, b5, b2, b4, b2, b6, b3, b5, b3, b6};
        }

        std::array<glm::vec4, 2 * 12 * 6 * 2> vertices = {};
        const std::array<std::pair<int, float>, 6> quad = {
            {{0, -1.0f}, {0, 1.0f}, {1, 1.0f}, {0, -1.0f}, {1, 1.0f}, {1, -1.0f}}};

        auto appendBox = [&](const std::array<glm::vec3, 2 * 12> &edges, size_t firstVertex) {
            size_t vertex = firstVertex;
            for (int edge = 0; edge < 12; ++edge)
            {
                const auto &a = edges[edge * 2];
                const auto &b = edges[edge * 2 + 1];
                for (const auto &[endpoint, side] : quad)
                {
                    vertices[vertex * 2] = glm::vec4(a, side);
                    vertices[vertex * 2 + 1] = glm::vec4(b, static_cast<float>(endpoint));
                    ++vertex;
                }
            }
        };

        appendBox(cameraEdges, 0);
        appendBox(blockEdges, 12 * 6);

        debugOffsetBuffer->synced = true;
        debugOffsetBuffer->updateData(vertices.data());

        const auto extent = renderer->getExtent();
        glm::vec4 debugParams(extent.x, extent.y, 2.0f, 0.0f);
        debugData->synced = true;
        debugData->updateData(&debugParams);
    }

    // Update entity offsets
    {
        entityMetadataBuffer->synced = true;
        entityMetadataBuffer->updateData(
            std::array<glm::vec4, 1>{{glm::vec4(Position(0, 0, 0) - camera.getPosRaw(), 1.0)}}.data());
    }

    // Update fog colors
    {
        util::OMTickerScope fogScope(ticker, "voxel.update.fogColor");
        cameraForward = camera.getForward();
        skyFogColor = calcActualFogColor();

        updateColor();
        updateFluidFog(camera);
        uploadFogData();
    }

    // Update chunk offsets & datas
    if (chunkManager->numChunks())
    {
        util::OMTickerScope cullingScope(ticker, "voxel.update.chunkCulling");
        const auto camPosNow = camera.getPosRaw();
        const float yawNow = camera.getYaw();
        const float pitchNow = camera.getPitch();
        const uint64_t loadVersionNow = chunkManager->loadVersion();

        const glm::vec2 extentNow = renderer->getExtent();
        const bool extentChanged = extentNow != lastExtent;
        lastExtent = extentNow;

        const bool cameraStill = !cameraMoved && yawNow == lastCameraYaw && pitchNow == lastCameraPitch;
        const bool chunksLoading = loadVersionNow != lastLoadVersion;
        bool skipCulling = cameraStill && !chunksLoading && !extentChanged && cullingReady && !meshRetryPending;

        const int effectiveRenderDistance = chunkRenderDistance;
        const float cullRadius = static_cast<float>(effectiveRenderDistance) * 16.0f;
        const float cullRadiusSq = cullRadius * cullRadius;

        lastCameraYaw = yawNow;
        lastCameraPitch = pitchNow;
        lastLoadVersion = loadVersionNow;

        if (chunkOffsetCache.size() != chunkManager->numChunks())
        {
            chunkOffsetCache.resize(chunkManager->numChunks(), glm::vec4{INFINITY});
            layerHasData.resize(chunkManager->numChunks(), false);
            meshUploaded.resize(chunkManager->numChunks(), false);
            skipCulling = false;
        }

        if (hideFrames.size() != chunkManager->numChunks())
        {
            hideFrames.assign(chunkManager->numChunks(), 0);
            skipCulling = false;
        }

        auto layerState = hashLayerState();

        pendingUnload = 0;

        // Occlusion culling: BFS from the camera's section, using the visibility matrix to tell whether a path can pass
        // through a section. Recompute only when the camera changes section or visibility data changes; data-driven
        // recomputes are throttled to 100ms.
        if (sectionVisibility.size() < static_cast<size_t>(chunkManager->numChunks()))
        {
            sectionVisibility.resize(static_cast<size_t>(chunkManager->numChunks()), 0);
        }

        const std::array<int64_t, 3> cameraSection = {cameraPos.chunkx, cameraPos.chunky, cameraPos.chunkz};
        const bool bfsCameraChanged = cameraSection != lastBfsSection;
        const bool bfsGraphChanged = graphVersion != bfsGraphVersion;
        const bool bfsThrottled = !bfsCameraChanged && std::chrono::duration_cast<std::chrono::milliseconds>(
                                                           std::chrono::steady_clock::now() - lastBfsTime)
                                                               .count() < 100;

        // Incrementally fill visibility data for candidate sections in range (limited per frame to avoid starving
        // geometry compilation)
        if (bfsOcclusionEnabled && !cullCandidates.empty())
        {
            int requested = 0;

            for (size_t n = 0; n < cullCandidates.size() && requested < 48; ++n)
            {
                const size_t idx = (visFillCursor + n) % cullCandidates.size();
                const int slot = cullCandidates[idx];

                if (static_cast<size_t>(slot) < sectionVisibility.size() && (sectionVisibility[slot] >> 63) != 0)
                {
                    continue;
                }

                compilerPool->requestVisibility(slot);
                ++requested;
            }

            visFillCursor = (visFillCursor + 48) % cullCandidates.size();
        }

        if (bfsOcclusionEnabled && (bfsCameraChanged || bfsGraphChanged) && !bfsThrottled)
        {
            lastBfsSection = cameraSection;
            lastBfsTime = std::chrono::steady_clock::now();
            bfsGraphVersion = graphVersion;
            bfsValid = false;

            chunkManager->withChunkMap([&](auto &chunkMap, const auto &chunks) -> void {
                bfsVisibleMask.assign(chunks.size(), 0);

                std::vector<uint8_t> entryMask(chunks.size(), 0);
                std::vector<int> bfsQueue;
                bfsQueue.reserve(4096);

                auto camIt = chunkMap.find(world::OMChunkIndex{cameraSection[0], cameraSection[1], cameraSection[2]});
                if (camIt == chunkMap.end())
                {
                    return;
                }

                const int64_t boxRange =
                    static_cast<int64_t>(effectiveRenderDistance > 0 ? effectiveRenderDistance : 1000) + 1;
                const int camSlot = camIt->second;
                entryMask[camSlot] = 0x3F;
                bfsQueue.push_back(camSlot);
                bfsVisibleMask[camSlot] = 1;

                static constexpr int dirs[6][3] = {{-1, 0, 0}, {1, 0, 0}, {0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}};
                static constexpr int opposite[6] = {1, 0, 3, 2, 5, 4};

                for (size_t qi = 0; qi < bfsQueue.size(); ++qi)
                {
                    const int slot = bfsQueue[qi];
                    const auto &slotChunk = chunks[slot];

                    if (!slotChunk)
                    {
                        continue;
                    }

                    const uint8_t em = entryMask[slot];
                    const uint64_t rawVis = static_cast<size_t>(slot) < sectionVisibility.size()
                                                ? sectionVisibility[slot]
                                                : static_cast<uint64_t>(0);
                    const bool visKnown = (rawVis >> 63) != 0;
                    const uint64_t visMatrix = rawVis & 0x7FFFFFFFFFFFFFFFull;

                    uint8_t exits = 0;

                    if (!visKnown)
                    {
                        // Not compiled yet: treat as fully permeable (conservative, avoids wrong culling)
                        exits = 0x3F;
                    }
                    else
                    {
                        for (int a = 0; a < 6; ++a)
                        {
                            if ((em & (1 << a)) != 0)
                            {
                                exits |= static_cast<uint8_t>((visMatrix >> (a * 6)) & 0x3F);
                            }
                        }
                    }

                    if (exits == 0)
                    {
                        continue;
                    }

                    for (int d = 0; d < 6; ++d)
                    {
                        if ((exits & (1 << d)) == 0)
                        {
                            continue;
                        }

                        const int64_t nx = slotChunk->chunkx + dirs[d][0];
                        const int64_t ny = slotChunk->chunky + dirs[d][1];
                        const int64_t nz = slotChunk->chunkz + dirs[d][2];

                        if (std::llabs(nx - cameraSection[0]) > boxRange ||
                            std::llabs(ny - cameraSection[1]) > boxRange ||
                            std::llabs(nz - cameraSection[2]) > boxRange)
                        {
                            continue;
                        }

                        auto nIt = chunkMap.find(world::OMChunkIndex{nx, ny, nz});
                        if (nIt == chunkMap.end())
                        {
                            continue;
                        }

                        const int nSlot = nIt->second;
                        if (!chunks[nSlot])
                        {
                            continue;
                        }

                        const uint8_t newEntry = static_cast<uint8_t>(1 << opposite[d]);
                        if ((entryMask[nSlot] & newEntry) == 0)
                        {
                            entryMask[nSlot] |= newEntry;
                            bfsVisibleMask[nSlot] = 1;
                            bfsQueue.push_back(nSlot);
                        }
                    }
                }

                bfsValid = true;
            });
        }

        auto syncSlotState = [&](const std::vector<std::shared_ptr<world::OMChunk<16>>> &chunks) -> void {
            if (chunkOffsetCache.size() < chunks.size())
            {
                chunkOffsetCache.resize(chunks.size(), glm::vec4{INFINITY});
            }
            if (layerHasData.size() < chunks.size())
            {
                layerHasData.resize(chunks.size(), false);
            }
            if (meshUploaded.size() < chunks.size())
            {
                meshUploaded.resize(chunks.size(), false);
            }
            if (hideFrames.size() < chunks.size())
            {
                hideFrames.resize(chunks.size(), 0);
            }
            if (hidingFlag.size() < chunks.size())
            {
                hidingFlag.resize(chunks.size(), 0);
            }
        };

        auto setOffset = [&](int index, const glm::vec4 &value) {
            if (index < 0 || static_cast<size_t>(index) >= chunkOffsetCache.size())
            {
                return;
            }

            if (chunkOffsetCache[index] != value)
            {
                chunkOffsetCache[index] = value;
                offsetCacheDirty = true;
            }
        };

        if (!skipCulling)
        {
            auto frusturm = Frustum::fromMatrix(camera.fetchProjMat() * camera.fetchViewMat());

            const int64_t cheapRange =
                static_cast<int64_t>(effectiveRenderDistance > 0 ? effectiveRenderDistance : 1000) + 1;
            const int64_t camChunkX = cameraPos.getChunkX();
            const int64_t camChunkZ = cameraPos.getChunkZ();

            const bool rebuildCandidates = cameraMoved || chunksLoading || extentChanged || cullCandidates.empty() ||
                                           static_cast<int>(cullCandidates.size()) > chunkManager->numChunks();

            chunkManager->withChunks([&](std::vector<std::shared_ptr<world::OMChunk<16>>> &chunks) -> void {
                syncSlotState(chunks);

                if (rebuildCandidates)
                {
                    cullCandidates.clear();
                    cullCandidates.reserve(chunks.size() / 8 + 16);

                    for (int ci = 0; ci < static_cast<int>(chunks.size()); ++ci)
                    {
                        auto &candidate = chunks[ci];

                        if (!candidate)
                        {
                            if (static_cast<size_t>(ci) < chunkOffsetCache.size() &&
                                !std::isinf(chunkOffsetCache[ci].x))
                            {
                                unloadChunk(ci);
                            }
                            setOffset(ci, glm::vec4{INFINITY});
                            continue;
                        }

                        const int64_t cdx = candidate->chunkx - camChunkX;
                        const int64_t cdz = candidate->chunkz - camChunkZ;

                        // Render distance is measured on complete chunk columns (16x16 horizontal), not on each
                        // 16x16x16 section: all sections of a column share the same distance state.
                        if (std::abs(cdx) <= cheapRange && std::abs(cdz) <= cheapRange)
                        {
                            cullCandidates.push_back(ci);
                        }
                        else
                        {
                            if (candidate->visible)
                            {
                                unloadChunk(ci);
                            }
                            candidate->visible = false;
                            setOffset(ci, glm::vec4{INFINITY});
                        }
                    }
                }

                for (int i : cullCandidates)
                {
                    if (i < 0 || static_cast<size_t>(i) >= chunks.size())
                    {
                        continue;
                    }

                    auto &ochk = chunks[i];
                    if (!ochk)
                    {
                        continue;
                    }

                    auto &chk = *ochk;

                    setOffset(i, glm::vec4{INFINITY});

                    if (chk.isEmpty())
                    {
                        if (chk.visible || (static_cast<size_t>(i) < layerHasData.size() && layerHasData[i]))
                        {
                            unloadChunk(i);
                            chk.visible = false;
                        }
                        hideFrames[i] = 0;
                        continue;
                    }

                    const int64_t dcx = chk.chunkx - camChunkX;
                    const int64_t dcz = chk.chunkz - camChunkZ;
                    const bool cheapFar = std::abs(dcx) > cheapRange || std::abs(dcz) > cheapRange;

                    bool visible = false;
                    bool beyondDistance = cheapFar;
                    float compileDistanceSq = 0.0f;
                    auto chunkOffset =
                        basics::OMPosition<16, int64_t, float>(chk.chunkx, chk.chunky, chk.chunkz) - camera.getPosRaw();

                    if (!cheapFar)
                    {
                        auto pp0 = chunkOffset;
                        auto pp1 =
                            basics::OMPosition<16, int64_t, float>(chk.chunkx + 1, chk.chunky + 1, chk.chunkz + 1) -
                            camera.getPosRaw();

                        visible = frusturm.cubeVisible(std::array<glm::vec3, 8>{{
                            {pp0.x, pp0.y, pp0.z},
                            {pp1.x, pp0.y, pp0.z},
                            {pp0.x, pp1.y, pp0.z},
                            {pp1.x, pp1.y, pp0.z},
                            {pp0.x, pp0.y, pp1.z},
                            {pp1.x, pp0.y, pp1.z},
                            {pp0.x, pp1.y, pp1.z},
                            {pp1.x, pp1.y, pp1.z},
                        }});

                        // Horizontal distance to the chunk column centre: a complete chunk is in range as a whole.
                        const float columnDx = chunkOffset.x + 8.0f;
                        const float columnDz = chunkOffset.z + 8.0f;
                        const float horizontalDistanceSq = columnDx * columnDx + columnDz * columnDz;

                        // Compile priority uses the true 3D distance from the camera to the
                        // section's AABB, not just its horizontal column distance. Sections
                        // near the camera's Y (the surface, when standing on terrain) are
                        // compiled before deep underground sections at the same X/Z.
                        auto axisDistance = [](float min, float max) -> float {
                            if (min > 0.0f)
                            {
                                return min;
                            }
                            if (max < 0.0f)
                            {
                                return -max;
                            }
                            return 0.0f;
                        };
                        const float dx = axisDistance(chunkOffset.x, chunkOffset.x + 16.0f);
                        const float dy = axisDistance(chunkOffset.y, chunkOffset.y + 16.0f);
                        const float dz = axisDistance(chunkOffset.z, chunkOffset.z + 16.0f);
                        compileDistanceSq = dx * dx + dy * dy + dz * dz;

                        beyondDistance = cullRadiusSq > 0.0f && horizontalDistanceSq > cullRadiusSq;
                        if (beyondDistance)
                        {
                            visible = false;
                        }
                    }

                    if (bfsOcclusionEnabled && bfsValid && static_cast<size_t>(i) < bfsVisibleMask.size() &&
                        bfsVisibleMask[i] == 0)
                    {
                        visible = false;
                    }

                    if (!visible)
                    {
                        // Keep recently visible chunks resident for a short grace period. Fast
                        // camera rotations can move a chunk out of the frustum and back in
                        // within a few frames; unloading immediately forces a full remesh and
                        // leaves visible gaps (showing the underground) while it compiles.
                        setOffset(i, glm::vec4{INFINITY});

                        if (chk.visible)
                        {
                            if (hideFrames[i] == 0 && static_cast<size_t>(i) < hidingFlag.size())
                            {
                                hidingFlag[i] = 1;
                                hidingChunks.push_back(i);
                            }

                            if (hideFrames[i] < OMVoxelManager::unloadDelay)
                            {
                                ++hideFrames[i];
                            }
                            else
                            {
                                unloadChunk(i);
                                chk.visible = false;
                                hideFrames[i] = 0;
                            }
                        }
                        else
                        {
                            if (static_cast<size_t>(i) < layerHasData.size() && layerHasData[i])
                            {
                                unloadChunk(i);
                            }
                            hideFrames[i] = 0;
                        }

                        continue;
                    }

                    hideFrames[i] = 0;
                    if (static_cast<size_t>(i) < hidingFlag.size())
                    {
                        hidingFlag[i] = 0;
                    }
                    setOffset(i, glm::vec4(chunkOffset, 1.0f));
                    const uint64_t dirtyStamp = chk.dirtyStamp();
                    const bool dirty = chk.isDirty();

                    // Dirty chunks must always force a rebuild. The previous code
                    // allowed the cache on the !visible / !meshUploaded branches,
                    // then cleared dirty below; the worker's !isDirty() cache-hit
                    // check could then accept a stale mesh and the chunk kept the
                    // fully-open boundary faces forever.
                    if (!chk.visible)
                    {
                        compilerPool->compile(i, !dirty, compileDistanceSq);
                        meshRetryPending = true;
                    }
                    else if (static_cast<size_t>(i) < meshUploaded.size() && !meshUploaded[i])
                    {
                        compilerPool->compile(i, !dirty, compileDistanceSq);
                        meshRetryPending = true;
                    }
                    else if (dirty)
                    {
                        compilerPool->compile(i, false, compileDistanceSq);
                    }

                    chk.solveDirty(dirtyStamp);
                    chk.visible = true;
                    if (static_cast<size_t>(i) < layerHasData.size())
                    {
                        layerHasData[i] = true;
                    }
                }
            });

            cullingReady = true;
        }
        else if (!hidingChunks.empty())
        {
            // Camera is still, but some chunks are in their delayed-unload grace
            // period. Advance only that small list instead of re-culling every
            // loaded chunk.
            int unloadBudget = 32;
            size_t write = 0;

            chunkManager->withChunks([&](std::vector<std::shared_ptr<world::OMChunk<16>>> &chunks) -> void {
                syncSlotState(chunks);

                for (size_t n = 0; n < hidingChunks.size(); ++n)
                {
                    const int i = hidingChunks[n];

                    if (i < 0 || static_cast<size_t>(i) >= chunks.size())
                    {
                        continue;
                    }

                    auto &chk = chunks[i];
                    if (!chk || !chk->visible || hideFrames[i] == 0)
                    {
                        if (static_cast<size_t>(i) < hidingFlag.size())
                        {
                            hidingFlag[i] = 0;
                        }
                        continue;
                    }

                    if (hideFrames[i] < OMVoxelManager::unloadDelay)
                    {
                        ++hideFrames[i];
                    }
                    else if (unloadBudget > 0)
                    {
                        --unloadBudget;
                        unloadChunk(i);
                        chk->visible = false;
                        hideFrames[i] = 0;
                        if (static_cast<size_t>(i) < hidingFlag.size())
                        {
                            hidingFlag[i] = 0;
                        }
                        continue;
                    }

                    hidingChunks[write++] = i;
                }
            });

            hidingChunks.resize(write);
        }

        bool chunkMetadataBufferReallocated = false;
        if (chunkOffsetCache.size() * sizeof(glm::vec4) > chunkMetadataBuffer->length)
        {
            renderer->unregisterBuffer(chunkMetadataBuffer.getTag());
            static uint64_t chunkOffsetGeneration = 1;
            chunkMetadataBuffer =
                OMRendererBufferRef(renderer, "voxel.chunkMetadata.g" + std::to_string(chunkOffsetGeneration++));
            renderer->registerBuffer(chunkMetadataBuffer.getTag(), UniformTexel,
                                     static_cast<uint64_t>(chunkManager->numChunks()) * sizeof(glm::vec4) * 2);
            chunkMetadataBuffer->format = basics::Vec4f;
            resources(pipeline)->bindInput(1, chunkMetadataBuffer);
            resources(complexPipeline)->bindInput(1, chunkMetadataBuffer);
            resources(fluidPipeline)->bindInput(1, chunkMetadataBuffer);
            resources(translucentPipeline)->bindInput(1, chunkMetadataBuffer);
            resources(translucentComplexPipeline)->bindInput(1, chunkMetadataBuffer);
            resources(translucentFluidPipeline)->bindInput(1, chunkMetadataBuffer);
            chunkMetadataBufferReallocated = true;
        }

        chunkMetadataBuffer->synced = true;

        const bool offsetsDirty = cameraMoved || chunkMetadataBufferReallocated || offsetCacheDirty ||
                                  chunkOffsetCache.size() != lastOffsetCount;

        if (offsetsDirty)
        {
            const uint64_t usedBytes = chunkOffsetCache.size() * sizeof(glm::vec4);
            chunkMetadataBuffer->updateDataPart(chunkOffsetCache.data(), 0,
                                                std::min<uint64_t>(usedBytes, chunkMetadataBuffer->length));

            static std::vector<glm::vec4> offsetGuard(512, glm::vec4{INFINITY});
            if (chunkMetadataBuffer->length > usedBytes)
            {
                const uint64_t guardBytes =
                    std::min<uint64_t>(chunkMetadataBuffer->length - usedBytes, offsetGuard.size() * sizeof(glm::vec4));
                chunkMetadataBuffer->updateDataPart(offsetGuard.data(), usedBytes, guardBytes);
            }

            lastOffsetCount = chunkOffsetCache.size();
            offsetUploadedOnce = true;
            offsetCacheDirty = false;
        }

        {
            util::OMTickerScope uploadScope(ticker, "voxel.update.upload");
            compilerPool->upload(
                voxelLayer, voxelComplexLayer, voxelFluidLayer, voxelTranslucentLayer, voxelTranslucentComplexLayer,
                voxelTranslucentFluidLayer,
                [&](int slot, world::OMChunkIndex origin, uint64_t vis) {
                    auto chk = chunkManager->getChunk(slot);
                    if (!chk || chk->chunkx != origin.x || chk->chunky != origin.y || chk->chunkz != origin.z)
                    {
                        return;
                    }

                    if (sectionVisibility.size() <= static_cast<size_t>(slot))
                    {
                        sectionVisibility.resize(static_cast<size_t>(slot) + 1, 0);
                    }

                    sectionVisibility[slot] = vis;
                    ++graphVersion;
                },
                [&](int slot) {
                    if (static_cast<size_t>(slot) < meshUploaded.size())
                    {
                        meshUploaded[slot] = true;
                        meshRetryPending = false;
                    }
                });
        }

        const bool layerStateChanged = layerState != hashLayerState();

        {
            const auto compactStart = std::chrono::steady_clock::now();

            auto fragmented = [](auto *layer) -> bool {
                const uint64_t live = layer->liveBytesCount();
                return layer->buf()->usedSize() > live + live / 4 + 128 * 1024;
            };

            auto budgetLeft = [&]() -> bool {
                return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - compactStart)
                           .count() < 1.0;
            };

            if (fragmented(voxelLayer) && budgetLeft())
            {
                voxelLayer->mergeStepTimed(0.3);
            }
            if (fragmented(voxelComplexLayer) && budgetLeft())
            {
                voxelComplexLayer->mergeStepTimed(0.3);
            }
            if (fragmented(voxelFluidLayer) && budgetLeft())
            {
                voxelFluidLayer->mergeStepTimed(0.3);
            }
            if (fragmented(voxelTranslucentLayer) && budgetLeft())
            {
                voxelTranslucentLayer->mergeStepTimed(0.3);
            }
            if (fragmented(voxelTranslucentComplexLayer) && budgetLeft())
            {
                voxelTranslucentComplexLayer->mergeStepTimed(0.3);
            }
            if (fragmented(voxelTranslucentFluidLayer) && budgetLeft())
            {
                voxelTranslucentFluidLayer->mergeStepTimed(0.3);
            }
        }

        voxelLayer->buf()->flushDirty();
        voxelComplexLayer->buf()->flushDirty();
        voxelFluidLayer->buf()->flushDirty();
        voxelTranslucentLayer->buf()->flushDirty();
        voxelTranslucentComplexLayer->buf()->flushDirty();
        voxelTranslucentFluidLayer->buf()->flushDirty();

        const std::array<uint32_t, 6> layerCapacities = {
            voxelLayer->buf()->totalSize,
            voxelComplexLayer->buf()->totalSize,
            voxelFluidLayer->buf()->totalSize,
            voxelTranslucentLayer->buf()->totalSize,
            voxelTranslucentComplexLayer->buf()->totalSize,
            voxelTranslucentFluidLayer->buf()->totalSize,
        };

        static std::array<uint32_t, 6> lastLayerCapacities = {};
        static auto lastRecordTime = std::chrono::steady_clock::now();
        static bool recordPending = false;

        const bool capacityChanged = layerCapacities != lastLayerCapacities;
        lastLayerCapacities = layerCapacities;

        if (layerStateChanged || capacityChanged || chunkMetadataBufferReallocated)
        {
            recordPending = true;
        }

        if (recordPending)
        {
            const bool forced = layerStateChanged || capacityChanged || chunkMetadataBufferReallocated;
            const auto now = std::chrono::steady_clock::now();
            const bool elapsedEnough =
                std::chrono::duration_cast<std::chrono::milliseconds>(now - lastRecordTime).count() >= 30;

            if (forced || elapsedEnough)
            {
                recordTask(false);
                lastRecordTime = now;
                recordPending = false;
            }
        }
    }
}

} // namespace openminecraft::renderer::common::wrap::voxel
