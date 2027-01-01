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

namespace openminecraft::renderer::common::wrap::voxel
{
void OMVoxelManager::updateCameraAim(basics::OMCamera &camera)
{
    // Voxel DDA + per-block AABB ray test. The camera position is kept as
    // (chunk, local) coordinates throughout; never collapse it into one float
    // world position or one int64 block coordinate. This preserves the full
    // usable world range and precision.
    const auto posRaw = camera.getPosRaw();
    const glm::vec3 direction = glm::normalize(camera.getForward());
    constexpr float reach = 6.0f;

    glm::vec3 localOrigin = {posRaw.localx - std::floor(posRaw.localx), posRaw.localy - std::floor(posRaw.localy),
                             posRaw.localz - std::floor(posRaw.localz)};

    int64_t chunkX = posRaw.chunkx;
    int64_t chunkY = posRaw.chunky;
    int64_t chunkZ = posRaw.chunkz;
    int localX = static_cast<int>(std::floor(posRaw.localx));
    int localY = static_cast<int>(std::floor(posRaw.localy));
    int localZ = static_cast<int>(std::floor(posRaw.localz));

    auto normalizeLocal = [](int64_t &chunk, int &local) {
        while (local < 0)
        {
            local += 16;
            --chunk;
        }
        while (local >= 16)
        {
            local -= 16;
            ++chunk;
        }
    };
    normalizeLocal(chunkX, localX);
    normalizeLocal(chunkY, localY);
    normalizeLocal(chunkZ, localZ);

    auto intersectAabb = [&](const OMVoxelAABB &box, float &hitDistance) -> bool {
        // OMVoxelShape AABBs are in 0..16 block units; the DDA origin is 0..1.
        const glm::vec3 min = box.offset / 16.0f;
        const glm::vec3 max = (box.offset + box.size) / 16.0f;
        float tMin = 0.0f;
        float tMax = reach;

        for (int axis = 0; axis < 3; ++axis)
        {
            const float d = direction[axis];
            const float o = localOrigin[axis];
            if (std::abs(d) < 1e-6f)
            {
                if (o < min[axis] || o > max[axis])
                {
                    return false;
                }
                continue;
            }

            float t1 = (min[axis] - o) / d;
            float t2 = (max[axis] - o) / d;
            if (t1 > t2)
            {
                std::swap(t1, t2);
            }
            tMin = std::max(tMin, t1);
            tMax = std::min(tMax, t2);
            if (tMin > tMax)
            {
                return false;
            }
        }

        if (tMax < 0.0f || tMin > reach)
        {
            return false;
        }
        hitDistance = tMin;
        return true;
    };

    const int stepX = direction.x >= 0.0f ? 1 : -1;
    const int stepY = direction.y >= 0.0f ? 1 : -1;
    const int stepZ = direction.z >= 0.0f ? 1 : -1;

    const float infinity = std::numeric_limits<float>::infinity();
    const float tDeltaX = std::abs(direction.x) > 1e-6f ? std::abs(1.0f / direction.x) : infinity;
    const float tDeltaY = std::abs(direction.y) > 1e-6f ? std::abs(1.0f / direction.y) : infinity;
    const float tDeltaZ = std::abs(direction.z) > 1e-6f ? std::abs(1.0f / direction.z) : infinity;

    float tMaxX = tDeltaX == infinity ? infinity
                                      : (stepX > 0 ? (1.0f - localOrigin.x) / std::abs(direction.x)
                                                   : localOrigin.x / std::abs(direction.x));
    float tMaxY = tDeltaY == infinity ? infinity
                                      : (stepY > 0 ? (1.0f - localOrigin.y) / std::abs(direction.y)
                                                   : localOrigin.y / std::abs(direction.y));
    float tMaxZ = tDeltaZ == infinity ? infinity
                                      : (stepZ > 0 ? (1.0f - localOrigin.z) / std::abs(direction.z)
                                                   : localOrigin.z / std::abs(direction.z));

    cameraAim = {};
    float currentT = 0.0f;

    while (currentT <= reach)
    {
        auto chunk = chunkManager->tryGetChunk({chunkX, chunkY, chunkZ});
        if (chunk)
        {
            const uint32_t blockStateId = chunk->fetch(localX, localY, localZ);

            bool selectable = false;
            const auto &blockStateRegistryRef = ::openminecraft::shell::data::block::blockStateRegistry;
            auto blockStateIt = blockStateRegistryRef.idToRegistry.find(blockStateId);
            if (blockStateIt != blockStateRegistryRef.idToRegistry.end())
            {
                const auto &block =
                    ::openminecraft::shell::data::block::blockRegistry.getRegistry(blockStateIt->second.block);
                switch (block.type)
                {
                case util::Ok:
                    selectable = block.unwrap()->get()->selectable;
                    break;
                case util::Err:
                    selectable = false;
                    break;
                }
            }

            if (blockStateId != chunk->airId && selectable)
            {
                const auto shape = compiler.handler->queryBlockstateShape(
                    blockStateId, compiler.handler->queryOcclusionShape(
                                      modelFetcher(blockStateId, chunkX, chunkY, chunkZ, localX, localY, localZ)));
                float bestHit = reach + 1.0f;
                for (const auto &box : shape.aabbs)
                {
                    float hit = 0.0f;
                    if (intersectAabb(box, hit) && hit < bestHit)
                    {
                        bestHit = hit;
                    }
                }

                if (bestHit <= reach)
                {
                    cameraAim.hit = true;
                    cameraAim.chunkX = chunkX;
                    cameraAim.chunkY = chunkY;
                    cameraAim.chunkZ = chunkZ;
                    cameraAim.localX = localX;
                    cameraAim.localY = localY;
                    cameraAim.localZ = localZ;
                    cameraAim.blockStateId = blockStateId;
                    // Hit point is relative to the selected block origin.
                    cameraAim.hitPoint = localOrigin + direction * bestHit;

                    const auto &registry = ::openminecraft::shell::data::block::blockStateRegistry;
                    auto registryIt = registry.idToRegistry.find(blockStateId);
                    if (registryIt != registry.idToRegistry.end())
                    {
                        cameraAim.blockName = registryIt->second.block.toPath();
                        const std::string props = registryIt->second.state.tosimple();
                        cameraAim.blockState =
                            props.empty() ? cameraAim.blockName : cameraAim.blockName + "[" + props + "]";
                    }

                    return;
                }
            }
        }

        if (tMaxX < tMaxY && tMaxX < tMaxZ)
        {
            localX += stepX;
            normalizeLocal(chunkX, localX);
            localOrigin.x -= static_cast<float>(stepX);
            currentT = tMaxX;
            tMaxX += tDeltaX;
        }
        else if (tMaxY < tMaxZ)
        {
            localY += stepY;
            normalizeLocal(chunkY, localY);
            localOrigin.y -= static_cast<float>(stepY);
            currentT = tMaxY;
            tMaxY += tDeltaY;
        }
        else
        {
            localZ += stepZ;
            normalizeLocal(chunkZ, localZ);
            localOrigin.z -= static_cast<float>(stepZ);
            currentT = tMaxZ;
            tMaxZ += tDeltaZ;
        }
    }
}

} // namespace openminecraft::renderer::common::wrap::voxel
