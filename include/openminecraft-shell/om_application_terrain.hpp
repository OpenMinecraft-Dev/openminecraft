#ifndef OM_APPLICATION_TERRAIN_HPP
#define OM_APPLICATION_TERRAIN_HPP

#include "openminecraft/world/om_world_chunkmanager.hpp"
#include "openminecraft/renderer/common/basics/om_camera.hpp"
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>

namespace openminecraft::shell::application
{
// Initial camera position: terrain offset in normal mode; above the chunk bounding box in preload mode
struct OMStartupCamera
{
    int64_t chunkX = 0, chunkY = 0, chunkZ = 0;
    float localX = 0.0f, localY = 0.0f, localZ = 0.0f;
    float yaw = 45.0f, pitch = -35.0f;
};

auto startupCamera() -> OMStartupCamera;

// Scan chunks_mapped asynchronously and teleport the camera when the bounding
// box is known. Must be called after the camera is constructed.
void schedulePreloadCamera(const std::shared_ptr<::openminecraft::renderer::common::basics::OMCamera> &camera);

// Terrain generation thread body: read from chunks_mapped with OM_CHUNK_PRELOAD, otherwise generate with Perlin
void runTerrainGeneration(world::OMChunkManager<16> &manager, std::atomic<bool> &stopProducing,
                          std::function<void(double)> statusReport);
} // namespace openminecraft::shell::application

#endif
