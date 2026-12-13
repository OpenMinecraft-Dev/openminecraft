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
} // namespace openminecraft::renderer::common::wrap::voxel
