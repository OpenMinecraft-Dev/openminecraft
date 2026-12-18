#include "openminecraft-shell/data/block/details/om_block_details.hpp"

namespace openminecraft::shell::data::block::details
{
auto OMSignBlock::fetchShape(const OMBlockState &state, renderer::common::wrap::voxel::OMVoxelShape shape)
    -> openminecraft::renderer::common::wrap::voxel::OMVoxelShape
{
    return {{{4, 0, 4}, {8, 16, 8}}};
}
} // namespace openminecraft::shell::data::block::details