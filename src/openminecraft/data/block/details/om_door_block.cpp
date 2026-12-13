#include "openminecraft-shell/data/block/details/om_block_details.hpp"
#include <iostream>

namespace openminecraft::shell::data::block::details
{
auto OMDoorBlock::fetchShape(const OMBlockState &state) -> renderer::common::wrap::voxel::OMVoxelShape
{
    std::cout << state.tosimple() << std::endl;
    return {{{0, 0, 0}, {3, 16, 16}}};
}
} // namespace openminecraft::shell::data::block::details