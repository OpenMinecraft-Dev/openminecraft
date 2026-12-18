#include "openminecraft-shell/data/block/details/om_block_details.hpp"

namespace openminecraft::shell::data::block::details
{
auto OMTallGrassBlock::fetchShape(const OMBlockState &state, renderer::common::wrap::voxel::OMVoxelShape shape)
    -> openminecraft::renderer::common::wrap::voxel::OMVoxelShape
{
    return {{{2, 0, 2}, {12, 13, 12}}};
}
} // namespace openminecraft::shell::data::block::details