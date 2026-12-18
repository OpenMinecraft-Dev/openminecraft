#include "openminecraft/renderer/common/wrap/voxel/om_renderer_voxel_manager.hpp"
#include "openminecraft/renderer/common/basics/om_camera.hpp"
#include <algorithm>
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

    // INFO: Draw the boundary of the union of a shape's AABBs instead of every box on its own.
    // Independent boxes duplicate shared edges and expose internal seams (stairs, fences...).
    // Coordinates are compressed into a grid and only edges between filled and empty cells are
    // emitted, which yields the outer outline only. Adjacent segments are merged into one line.
    auto appendShapeOutline = [&](const OMVoxelShape &shape, const glm::vec3 &origin) {
        if (shape.aabbs.empty())
        {
            return;
        }

        std::vector<float> xs, ys, zs;
        xs.reserve(shape.aabbs.size() * 2);
        ys.reserve(shape.aabbs.size() * 2);
        zs.reserve(shape.aabbs.size() * 2);

        for (const auto &box : shape.aabbs)
        {
            if (box.size.x <= 0.0f || box.size.y <= 0.0f || box.size.z <= 0.0f)
            {
                continue;
            }

            xs.push_back(box.offset.x);
            xs.push_back(box.offset.x + box.size.x);
            ys.push_back(box.offset.y);
            ys.push_back(box.offset.y + box.size.y);
            zs.push_back(box.offset.z);
            zs.push_back(box.offset.z + box.size.z);
        }

        auto collapse = [](std::vector<float> &v) {
            std::sort(v.begin(), v.end());
            v.erase(std::unique(v.begin(), v.end()), v.end());
        };
        collapse(xs);
        collapse(ys);
        collapse(zs);

        if (xs.size() < 2 || ys.size() < 2 || zs.size() < 2)
        {
            return;
        }

        const int nx = static_cast<int>(xs.size()) - 1;
        const int ny = static_cast<int>(ys.size()) - 1;
        const int nz = static_cast<int>(zs.size()) - 1;

        auto filled = [&](int cx, int cy, int cz) -> bool {
            if (cx < 0 || cy < 0 || cz < 0 || cx >= nx || cy >= ny || cz >= nz)
            {
                return false;
            }

            const glm::vec3 center{(xs[cx] + xs[cx + 1]) * 0.5f, (ys[cy] + ys[cy + 1]) * 0.5f,
                                   (zs[cz] + zs[cz + 1]) * 0.5f};

            for (const auto &box : shape.aabbs)
            {
                if (box.size.x > 0.0f && box.size.y > 0.0f && box.size.z > 0.0f && box.contains(center))
                {
                    return true;
                }
            }

            return false;
        };

        // A grid line is part of the outline unless the four cells around it are all filled,
        // all empty, or form a half-plane (two adjacent filled cells): the last case is a line
        // lying inside a flat face and must not be drawn.
        auto boundary = [](bool a, bool b, bool c, bool d) -> bool {
            const int count = static_cast<int>(a) + static_cast<int>(b) + static_cast<int>(c) + static_cast<int>(d);

            if (count == 0 || count == 4)
            {
                return false;
            }
            if (count == 1 || count == 3)
            {
                return true;
            }

            // count == 2: adjacent cells share an edge (flat surface), diagonal cells do not.
            const bool adjacent = (a && b) || (a && c) || (b && d) || (c && d);
            return !adjacent;
        };

        auto toWorld = [&](float x, float y, float z) { return origin + glm::vec3(x, y, z) / 16.0f; };

        // Edges along X: fixed (ys[i], zs[j]).
        for (int i = 0; i < static_cast<int>(ys.size()); ++i)
        {
            for (int j = 0; j < static_cast<int>(zs.size()); ++j)
            {
                int run = -1;

                for (int k = 0; k <= nx; ++k)
                {
                    const bool edge =
                        k < nx &&
                        boundary(filled(k, i - 1, j - 1), filled(k, i - 1, j), filled(k, i, j - 1), filled(k, i, j));

                    if (edge && run < 0)
                    {
                        run = k;
                    }
                    else if (!edge && run >= 0)
                    {
                        appendEdge(toWorld(xs[run], ys[i], zs[j]), toWorld(xs[k], ys[i], zs[j]));
                        run = -1;
                    }
                }
            }
        }

        // Edges along Y: fixed (xs[i], zs[j]).
        for (int i = 0; i < static_cast<int>(xs.size()); ++i)
        {
            for (int j = 0; j < static_cast<int>(zs.size()); ++j)
            {
                int run = -1;

                for (int k = 0; k <= ny; ++k)
                {
                    const bool edge =
                        k < ny &&
                        boundary(filled(i - 1, k, j - 1), filled(i - 1, k, j), filled(i, k, j - 1), filled(i, k, j));

                    if (edge && run < 0)
                    {
                        run = k;
                    }
                    else if (!edge && run >= 0)
                    {
                        appendEdge(toWorld(xs[i], ys[run], zs[j]), toWorld(xs[i], ys[k], zs[j]));
                        run = -1;
                    }
                }
            }
        }

        // Edges along Z: fixed (xs[i], ys[j]).
        for (int i = 0; i < static_cast<int>(xs.size()); ++i)
        {
            for (int j = 0; j < static_cast<int>(ys.size()); ++j)
            {
                int run = -1;

                for (int k = 0; k <= nz; ++k)
                {
                    const bool edge =
                        k < nz &&
                        boundary(filled(i - 1, j - 1, k), filled(i - 1, j, k), filled(i, j - 1, k), filled(i, j, k));

                    if (edge && run < 0)
                    {
                        run = k;
                    }
                    else if (!edge && run >= 0)
                    {
                        appendEdge(toWorld(xs[i], ys[j], zs[run]), toWorld(xs[i], ys[j], zs[k]));
                        run = -1;
                    }
                }
            }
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

        // INFO: multi-part shapes (stairs, fences, layers...) must show a single outer outline.
        // Drawing every AABB independently duplicates shared edges and exposes internal seams,
        // so the shape is treated as the union of its AABBs: coordinates are compressed into a
        // grid, cells are filled, and only edges where filled and empty cells meet are emitted
        // (the boundary of the union). Consecutive boundary segments are merged into one line.
        appendShapeOutline(shape, blockOrigin);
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
