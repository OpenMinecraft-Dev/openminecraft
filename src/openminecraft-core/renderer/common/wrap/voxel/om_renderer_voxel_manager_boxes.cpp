#include "openminecraft/renderer/common/wrap/voxel/om_renderer_voxel_manager.hpp"
#include "openminecraft/renderer/common/basics/om_camera.hpp"
#include <array>
#include <cstdint>
#include <utility>
#include <vector>
#include <glm/glm.hpp>

namespace openminecraft::renderer::common::wrap::voxel
{
void OMVoxelManager::updateDebugBoxes(basics::OMCamera &camera)
{
    using Position = basics::OMPosition<16, int64_t, float>;
    const auto cameraPos = camera.getPosRaw();
    const auto cameraOrigin = camera.getPosRaw();

    std::vector<glm::vec4> vertices;
    vertices.reserve(72 * 4);

    const std::array<std::pair<int, float>, 6> quad = {
        {{0, -1.0f}, {0, 1.0f}, {1, 1.0f}, {0, -1.0f}, {1, 1.0f}, {1, -1.0f}}};
    static constexpr std::array<std::pair<int, int>, 12> edgeIndices = {{
        {0, 1}, {0, 2}, {0, 3}, {7, 4}, {7, 5}, {7, 6},
        {1, 4}, {1, 5}, {2, 4}, {2, 6}, {3, 5}, {3, 6},
    }};

    auto appendEdge = [&](glm::vec3 a, glm::vec3 b) {
        for (const auto &[endpoint, side] : quad)
        {
            vertices.emplace_back(a, side);
            vertices.emplace_back(b, static_cast<float>(endpoint));
        }
    };

    auto appendBox = [&](const std::array<glm::vec3, 8> &corners) {
        for (const auto &[a, b] : edgeIndices)
        {
            appendEdge(corners[a], corners[b]);
        }
    };

    // Camera section box.
    const std::array<Position, 8> cameraCorners = {
        Position(cameraPos.chunkx, cameraPos.chunky, cameraPos.chunkz),
        Position(cameraPos.chunkx + 1, cameraPos.chunky, cameraPos.chunkz),
        Position(cameraPos.chunkx, cameraPos.chunky + 1, cameraPos.chunkz),
        Position(cameraPos.chunkx, cameraPos.chunky, cameraPos.chunkz + 1),
        Position(cameraPos.chunkx + 1, cameraPos.chunky + 1, cameraPos.chunkz),
        Position(cameraPos.chunkx + 1, cameraPos.chunky, cameraPos.chunkz + 1),
        Position(cameraPos.chunkx, cameraPos.chunky + 1, cameraPos.chunkz + 1),
        Position(cameraPos.chunkx + 1, cameraPos.chunky + 1, cameraPos.chunkz + 1),
    };

    std::array<glm::vec3, 8> cameraBox = {};
    for (int i = 0; i < 8; ++i)
    {
        cameraBox[i] = cameraCorners[i] - cameraOrigin;
    }
    appendBox(cameraBox);

    // Aimed block: build one wireframe box per shape AABB (stairs, fences, layers...).
    if (cameraAim.hit)
    {
        const glm::vec3 blockOrigin =
            Position(cameraAim.chunkX, cameraAim.chunkY, cameraAim.chunkZ, static_cast<float>(cameraAim.localX),
                     static_cast<float>(cameraAim.localY), static_cast<float>(cameraAim.localZ)) -
            cameraOrigin;

        const auto model = modelFetcher(cameraAim.blockStateId, cameraAim.chunkX, cameraAim.chunkY,
                                        cameraAim.chunkZ, cameraAim.localX, cameraAim.localY, cameraAim.localZ);
        const auto shape = compiler.handler->queryBlockstateShape(
            cameraAim.blockStateId, compiler.handler->queryOcclusionShape(static_cast<int>(model)));

        // Vanilla ShapeRenderer draws every AABB independently (all 12 edges),
        // so shared/internal edges stay visible for stairs and similar shapes.
        for (const auto &box : shape.aabbs)
        {
            const glm::vec3 min = box.offset / 16.0f;
            const glm::vec3 max = (box.offset + box.size) / 16.0f;
            const glm::vec3 lo = blockOrigin + min;
            const glm::vec3 hi = blockOrigin + max;

            const std::array<glm::vec3, 8> corners = {
                glm::vec3(lo.x, lo.y, lo.z), glm::vec3(hi.x, lo.y, lo.z), glm::vec3(lo.x, hi.y, lo.z),
                glm::vec3(lo.x, lo.y, hi.z), glm::vec3(hi.x, hi.y, lo.z), glm::vec3(hi.x, lo.y, hi.z),
                glm::vec3(lo.x, hi.y, hi.z), glm::vec3(hi.x, hi.y, hi.z),
            };
            appendBox(corners);
        }
    }

    const uint32_t vertexCount = static_cast<uint32_t>(vertices.size());
    const uint64_t requiredBytes = static_cast<uint64_t>(vertices.size()) * 2 * sizeof(glm::vec4);

    bool reallocated = false;
    if (requiredBytes > debugOffsetBuffer->length)
    {
        renderer->unregisterBuffer(debugOffsetBuffer.getTag());
        static uint64_t debugBufferGeneration = 1;
        debugOffsetBuffer =
            OMRendererBufferRef(renderer, "voxel.debugOffset.g" + std::to_string(debugBufferGeneration++));
        renderer->registerBuffer(debugOffsetBuffer.getTag(), VertexData, requiredBytes);
        reallocated = true;
    }

    debugOffsetBuffer->synced = true;
    // Zero-fill the unused tail. If a previous frame recorded a larger draw
    // count (or a shape shrank), stale vertices would otherwise be rendered as
    // random lines until the next re-record.
    std::vector<glm::vec4> upload = vertices;
    upload.resize(static_cast<size_t>(debugOffsetBuffer->length / sizeof(glm::vec4)), glm::vec4(0.0f));
    debugOffsetBuffer->updateData(upload.data());

    const auto extent = renderer->getExtent();
    glm::vec4 debugParams(extent.x, extent.y, 2.0f, 0.0f);
    debugData->synced = true;
    debugData->updateData(&debugParams);

    // The task records the vertex buffer handle and the draw count. Changing
    // either requires a re-record, exactly like chunk offset buffer growth.
    if (reallocated || vertexCount != debugWireVertexCount)
    {
        debugWireVertexCount = vertexCount;
        recordTask(true);
    }
}

} // namespace openminecraft::renderer::common::wrap::voxel
