#ifndef OM_RENDERER_VOXEL_COMPILER_HPP
#define OM_RENDERER_VOXEL_COMPILER_HPP

#include "openminecraft/log/om_log_common.hpp"
#include "openminecraft/renderer/common/wrap/voxel/om_renderer_voxel_objects.hpp"
#include "openminecraft/world/om_world_chunk.hpp"
#include <array>
#include <functional>
#include <atomic>
#include <memory>
#include <tuple>

namespace openminecraft::renderer::common::wrap::voxel
{
// Compute a 6x6 face visibility matrix from the 16x16x16 opaque occupancy grid (bit63 = known)
auto computeSectionVisibility(const std::array<uint8_t, 4096> &blocking) -> uint64_t;

struct OMVoxelNeighborCache
{
    std::array<uint32_t, 18 * 18 * 18> data{};

    auto at(int x, int y, int z) const -> uint32_t
    {
        return data[static_cast<size_t>((y + 1) * 18 * 18 + (x + 1) * 18 + (z + 1))];
    }
    auto mutableAt(int x, int y, int z) -> uint32_t &
    {
        return data[static_cast<size_t>((y + 1) * 18 * 18 + (x + 1) * 18 + (z + 1))];
    }
};

void setActiveNeighborCache(OMVoxelNeighborCache *cache);

struct OMVoxelCompileOutput
{
    std::vector<OMVoxel> cutout;
    std::vector<OMVoxelComplex> cutoutComplex;
    std::vector<OMVoxelFluid> fluid;
    std::vector<OMVoxel> translucent;
    std::vector<OMVoxelComplex> translucentComplex;
    std::vector<OMVoxelFluid> translucentFluid;
    std::array<uint8_t, 4096> blocking{};
};

class OMVoxelCompiler
{
  public:
    OMVoxelCompiler();
    ~OMVoxelCompiler();

    auto queryBlockState(const world::OMChunk<16> &, std::function<uint32_t(glm::ivec3, int64_t, int64_t, int64_t)>,
                         int x, int y, int z) -> uint32_t;
    auto computeAO(const world::OMChunk<16> &, std::function<uint32_t(glm::ivec3, int64_t, int64_t, int64_t)>, int x,
                   int y, int z, OMVoxelFacing, int bsid, int pid,
                   const OMVoxelAABB *currentBox = nullptr)
        -> std::tuple<uint8_t, uint8_t, uint8_t, uint8_t>;
    auto checkSkipRendering(const world::OMChunk<16> &, std::function<uint32_t(glm::ivec3, int64_t, int64_t, int64_t)>,
                            glm::ivec3, OMVoxelFacing, uint32_t) -> bool;
    auto checkVoxelOcculusion(const world::OMChunk<16> &,
                              std::function<uint32_t(glm::ivec3, int64_t, int64_t, int64_t)>, glm::ivec3,
                              OMVoxelFacing face, OMVoxelFacing cullFace, uint32_t id, int pid,
                              int currentModelId = -1, const OMVoxelAABB *currentBox = nullptr,
                              int currentNumParts = -1) -> bool;
    auto checkFluidState(const world::OMChunk<16> &, std::function<uint32_t(glm::ivec3, int64_t, int64_t, int64_t)>,
                         glm::ivec3, uint32_t id) -> std::tuple<std::array<uint8_t, 4>, std::vector<OMVoxelFacing>>;
    auto compile(const world::OMChunk<16> &, std::function<uint32_t(glm::ivec3, int64_t, int64_t, int64_t)>,
                 int chunkid, OMVoxelCompileOutput &) -> void;

    // Visibility-only scan (no mesh generation): fill visibility data for all chunks used by occlusion-culling BFS
    auto computeVisibility(const world::OMChunk<16> &, std::function<uint32_t(glm::ivec3, int64_t, int64_t, int64_t)>)
        -> uint64_t;

    // Real air block-state id (0 is a valid solid block id, so "air" must never be hard-coded as 0).
    std::atomic<uint32_t> airId{0};
    OMVoxelHandler *handler = new OMVoxelHandlerDummy();
    std::function<uint32_t(uint32_t, uint64_t, uint64_t, uint64_t, int, int, int)> modelFetcher;

    std::shared_ptr<OMChunkPaletteProvider> paletteProvider = nullptr;

  private:
    log::OMLogger logger;
};

} // namespace openminecraft::renderer::common::wrap::voxel

#endif
