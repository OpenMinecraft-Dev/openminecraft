#include "openminecraft-shell/data/block/details/om_block_details.hpp"
#include <iostream>
#include <string>

namespace openminecraft::shell::data::block::details
{
namespace
{
using openminecraft::renderer::common::wrap::voxel::OMVoxelShape;

// INFO: door panels are 3/16 of a block thick, shapes use 1/16 block units (0..16).
// The name of each shape is the FACING value whose closed door rests on that side:
//   NORTH -> z 13..16 (south edge)
//   SOUTH -> z 0..3   (north edge)
//   EAST  -> x 0..3   (west edge)
//   WEST  -> x 13..16 (east edge)
static auto shapeNorthPanel() -> OMVoxelShape
{
    return OMVoxelShape{{{0, 0, 0}, {16, 16, 3}}};
}

static auto shapeSouthPanel() -> OMVoxelShape
{
    return OMVoxelShape{{{0, 0, 13}, {16, 16, 3}}};
}

static auto shapeEastPanel() -> OMVoxelShape
{
    return OMVoxelShape{{{0, 0, 0}, {3, 16, 16}}};
}

static auto shapeWestPanel() -> OMVoxelShape
{
    return OMVoxelShape{{{13, 0, 0}, {3, 16, 16}}};
}

static auto property(const OMBlockState &state, const char *name, const char *fallback) -> std::string
{
    const auto it = state.properties.find(name);
    return it == state.properties.end() ? std::string(fallback) : it->second;
}
} // namespace

auto OMDoorBlock::fetchShape(const OMBlockState &state, renderer::common::wrap::voxel::OMVoxelShape)
    -> openminecraft::renderer::common::wrap::voxel::OMVoxelShape
{
    std::cout << state.tosimple() << std::endl;
    const std::string facing = property(state, "facing", "north");
    const std::string hinge = property(state, "hinge", "left");
    const bool open = property(state, "open", "false") == "true";
    const bool hingeRight = hinge == "right";

    if (!open)
    {
        if (facing == "south")
        {
            return shapeSouthPanel();
        }
        if (facing == "east")
        {
            return shapeEastPanel();
        }
        if (facing == "west")
        {
            return shapeWestPanel();
        }

        return shapeNorthPanel();
    }

    // INFO: an open door rotates 90 degrees around its hinge, so the panel ends up on one
    // of the two sides perpendicular to FACING. This mirrors vanilla DoorBlock#getShape.
    if (facing == "south")
    {
        return hingeRight ? shapeEastPanel() : shapeWestPanel();
    }
    if (facing == "west")
    {
        return hingeRight ? shapeSouthPanel() : shapeNorthPanel();
    }
    if (facing == "east")
    {
        return hingeRight ? shapeNorthPanel() : shapeSouthPanel();
    }

    // facing == north
    return hingeRight ? shapeWestPanel() : shapeEastPanel();
}
} // namespace openminecraft::shell::data::block::details
