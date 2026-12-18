#ifndef OM_BLOCK_DETAILS_HPP
#define OM_BLOCK_DETAILS_HPP

#include "openminecraft-shell/data/block/om_block.hpp"
namespace openminecraft::shell::data::block::details
{
class OMDoorBlock : public OMBlock
{
  public:
    auto fetchShape(const OMBlockState &state, renderer::common::wrap::voxel::OMVoxelShape)
        -> renderer::common::wrap::voxel::OMVoxelShape override;
};

class OMSignBlock : public OMBlock
{
  public:
    auto fetchShape(const OMBlockState &state, renderer::common::wrap::voxel::OMVoxelShape)
        -> renderer::common::wrap::voxel::OMVoxelShape override;
};

class OMHangingSignBlock : public OMBlock
{
  public:
    auto fetchShape(const OMBlockState &state, renderer::common::wrap::voxel::OMVoxelShape)
        -> renderer::common::wrap::voxel::OMVoxelShape override;
};

class OMTallGrassBlock : public OMBlock
{
  public:
    auto fetchShape(const OMBlockState &state, renderer::common::wrap::voxel::OMVoxelShape)
        -> renderer::common::wrap::voxel::OMVoxelShape override;
};
} // namespace openminecraft::shell::data::block::details

#endif