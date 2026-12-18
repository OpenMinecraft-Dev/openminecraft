#include "openminecraft-shell/data/block/details/om_block_details.hpp"

namespace openminecraft::shell::data::block::details
{
auto OMHangingSignBlock::fetchShape(const OMBlockState &state, renderer::common::wrap::voxel::OMVoxelShape shape)
    -> openminecraft::renderer::common::wrap::voxel::OMVoxelShape
{
    if (!state.properties.count("rotation"))
    {
        return shape;
    }

    auto prop = state.properties.at("rotation");
    if (prop == "0" || prop == "4" || prop == "8" || prop == "12")
    {
        return shape;
    }

    return {{{3, 0, 3}, {10, 16, 10}}};
}
} // namespace openminecraft::shell::data::block::details