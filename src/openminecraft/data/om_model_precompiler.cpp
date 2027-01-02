#include <iostream>
#include <memory>
#include <utility>
#include <vector>

#include "openminecraft-shell/data/om_model_precompiler.hpp"
#include "fmt/format.h"
#include "glm/common.hpp"
#include "glm/fwd.hpp"
#include "openminecraft-shell/data/block/om_block_registry.hpp"
#include "openminecraft-shell/data/block/om_blockstate_registry.hpp"
#include "openminecraft-shell/data/om_identifier.hpp"
#include "openminecraft/compiler/json/om_compiler_ast_builder_json.hpp"
#include "openminecraft/compiler/json/om_compiler_ast_json.hpp"
#include "openminecraft/renderer/common/wrap/voxel/om_renderer_voxel_objects.hpp"
#include "openminecraft/util/om_util_result.hpp"
#include "openminecraft/vfs/om_vfs_base.hpp"

using namespace openminecraft;
using namespace openminecraft::compiler;
using namespace openminecraft::renderer::common::wrap::voxel;

namespace openminecraft::shell::data
{
OMModelPrecompiler::OMModelPrecompiler(std::string root, OMTextureAtlas *atlas)
    : root(std::move(root)), logger("OMModelPrecompiler", this), textureAtlas(*atlas)
{
}

auto OMModelPrecompiler::queryPartRotationAngleExt(int modelId, int pid) -> glm::vec3
{
    return blockModels[modelId].parts[pid].rotateAngleExt;
}

static auto fromSide(std::string s) -> OMModelCullSide
{
    using namespace binary::hash;
    switch (hash_compile_time(s.c_str()))
    {
    case "down"_hash:
        return Down;
    case "up"_hash:
        return Up;
    case "south"_hash:
        return South;
    case "north"_hash:
        return North;
    case "east"_hash:
        return East;
    case "west"_hash:
        return West;
    default:
        return None;
    }
}

static auto fromAxis(std::string s) -> OMModelAxis
{
    using namespace binary::hash;
    switch (hash_compile_time(s.c_str()))
    {
    default:
    case "x"_hash:
        return X;
    case "y"_hash:
        return Y;
    case "z"_hash:
        return Z;
    }
}
auto OMModelPrecompiler::querySkipsRendering(int modelId, int tgmodelId,
                                             openminecraft::renderer::common::wrap::voxel::OMVoxelFacing d) -> bool
{
    const auto &b = block::blockStateRegistry.idToRegistry[modelId];
    const auto &tb = block::blockStateRegistry.idToRegistry[tgmodelId];
    auto block = block::blockRegistry.getRegistry(b.block);
    switch (block.type)
    {
    case util::Ok:
        return block.unwrap()->get()->skipsRendering(b, tb, d);
    default:
    case util::Err:
        return false;
    }
}
auto OMModelPrecompiler::queryTranslucent(int modelId) -> bool
{
    return blockModels[modelId].translucent;
}

auto OMModelPrecompiler::querySolidRender(int modelId) -> bool
{
    return blockModels[modelId].isSolidRender;
}

auto OMModelPrecompiler::queryPartFaceSecondaryTexture(int modelId, int pid,
                                                       openminecraft::renderer::common::wrap::voxel::OMVoxelFacing f)
    -> bool
{
    switch (f)
    {
    default:
    case ::NegX:
        return blockModels[modelId].parts[pid].west.secondaryTex;
    case ::PosX:
        return blockModels[modelId].parts[pid].east.secondaryTex;
    case ::NegZ:
        return blockModels[modelId].parts[pid].north.secondaryTex;
    case ::PosZ:
        return blockModels[modelId].parts[pid].south.secondaryTex;
    case ::NegY:
        return blockModels[modelId].parts[pid].down.secondaryTex;
    case ::PosY:
        return blockModels[modelId].parts[pid].up.secondaryTex;
    }
}
auto OMModelPrecompiler::queryPartRotationAngleF(int modelId, int pid) -> float
{
    return blockModels[modelId].parts[pid].rotateAngle;
}

auto OMModelPrecompiler::queryPartComplex(int modelId, int pid) -> bool
{
    return blockModels[modelId].partComplex[pid];
}

auto OMModelPrecompiler::queryPartShade(int modelId, int pid) -> bool
{
    return blockModels[modelId].parts[pid].shade;
}
auto OMModelPrecompiler::queryPartAmbientOcclusion(int modelId, int pid) -> bool
{
    return blockModels[modelId].partAmbientOcculusion[pid];
}

auto OMModelPrecompiler::queryOcclusionShape(int modelId) -> OMVoxelShape
{
    std::vector<OMVoxelAABB> r;
    for (auto &part : blockModels[modelId].parts)
    {
        r.emplace_back(OMVoxelAABB{part.from, part.to - part.from});
    }

    return {r};
}

auto OMModelPrecompiler::queryPartAABB(int modelId, int pid) -> OMVoxelAABB
{
    return {blockModels[modelId].parts[pid].from,
            blockModels[modelId].parts[pid].to - blockModels[modelId].parts[pid].from};
}

auto OMModelPrecompiler::queryNumParts(int modelId) -> int
{
    return blockModels[modelId].parts.size();
}
auto OMModelPrecompiler::queryPartFaceEnabled(int modelId, int pid, ::OMVoxelFacing f) -> bool
{
    switch (f)
    {
    default:
    case ::NegX:
        return blockModels[modelId].parts[pid].enableWest;
    case ::PosX:
        return blockModels[modelId].parts[pid].enableEast;
    case ::NegZ:
        return blockModels[modelId].parts[pid].enableNorth;
    case ::PosZ:
        return blockModels[modelId].parts[pid].enableSouth;
    case ::NegY:
        return blockModels[modelId].parts[pid].enableDown;
    case ::PosY:
        return blockModels[modelId].parts[pid].enableUp;
    }
}
auto OMModelPrecompiler::queryPartFaceTex(int modelId, int pid, ::OMVoxelFacing f) -> int
{
    switch (f)
    {
    default:
    case ::NegX:
        return blockModels[modelId].parts[pid].west.textureid;
    case ::PosX:
        return blockModels[modelId].parts[pid].east.textureid;
    case ::NegZ:
        return blockModels[modelId].parts[pid].north.textureid;
    case ::PosZ:
        return blockModels[modelId].parts[pid].south.textureid;
    case ::NegY:
        return blockModels[modelId].parts[pid].down.textureid;
    case ::PosY:
        return blockModels[modelId].parts[pid].up.textureid;
    }
}
auto cullFaceTo(OMModelCullSide s) -> ::OMVoxelFacing
{
    switch (s)
    {
    case Down:
        return NegY;
    case Up:
        return PosY;
    case South:
        return PosZ;
    case North:
        return NegZ;
    case West:
        return NegX;
    case East:
        return PosX;
    default:
    case None:
        return openminecraft::renderer::common::wrap::voxel::None;
    }
}
auto OMModelPrecompiler::queryPartFaceCull(int modelId, int pid, ::OMVoxelFacing f) -> ::OMVoxelFacing
{
    switch (f)
    {
    default:
    case ::NegX:
        return cullFaceTo(blockModels[modelId].parts[pid].west.cull);
    case ::PosX:
        return cullFaceTo(blockModels[modelId].parts[pid].east.cull);
    case ::NegZ:
        return cullFaceTo(blockModels[modelId].parts[pid].north.cull);
    case ::PosZ:
        return cullFaceTo(blockModels[modelId].parts[pid].south.cull);
    case ::NegY:
        return cullFaceTo(blockModels[modelId].parts[pid].down.cull);
    case ::PosY:
        return cullFaceTo(blockModels[modelId].parts[pid].up.cull);
    }
}

auto OMModelPrecompiler::queryPartFaceUV(int modelId, int pid,
                                         openminecraft::renderer::common::wrap::voxel::OMVoxelFacing f) -> glm::vec4
{
    glm::vec2 uv0, uv1;
    switch (f)
    {
    default:
    case ::NegX:
        uv0 = blockModels[modelId].parts[pid].west.uv0;
        uv1 = blockModels[modelId].parts[pid].west.uv1;
        break;
    case ::PosX:
        uv0 = blockModels[modelId].parts[pid].east.uv0;
        uv1 = blockModels[modelId].parts[pid].east.uv1;
        break;
    case ::NegZ:
        uv0 = blockModels[modelId].parts[pid].north.uv0;
        uv1 = blockModels[modelId].parts[pid].north.uv1;
        break;
    case ::PosZ:
        uv0 = blockModels[modelId].parts[pid].south.uv0;
        uv1 = blockModels[modelId].parts[pid].south.uv1;
        break;
    case ::NegY:
        uv0 = blockModels[modelId].parts[pid].down.uv0;
        uv1 = blockModels[modelId].parts[pid].down.uv1;
        break;
    case ::PosY:
        uv0 = blockModels[modelId].parts[pid].up.uv0;
        uv1 = blockModels[modelId].parts[pid].up.uv1;
        break;
    }
    return {uv0.x, uv0.y, uv1.x, uv1.y};
}

auto OMModelPrecompiler::queryPartFaceRotation(int modelId, int pid,
                                               openminecraft::renderer::common::wrap::voxel::OMVoxelFacing f) -> int
{
    switch (f)
    {
    default:
    case ::NegX:
        return blockModels[modelId].parts[pid].west.rotation / 90;
    case ::PosX:
        return blockModels[modelId].parts[pid].east.rotation / 90;
    case ::NegZ:
        return blockModels[modelId].parts[pid].north.rotation / 90;
    case ::PosZ:
        return blockModels[modelId].parts[pid].south.rotation / 90;
    case ::NegY:
        return blockModels[modelId].parts[pid].down.rotation / 90;
    case ::PosY:
        return blockModels[modelId].parts[pid].up.rotation / 90;
    }
}

auto OMModelPrecompiler::queryPartFaceTint(int modelId, int pid, ::OMVoxelFacing f) -> int
{
    switch (f)
    {
    default:
    case ::NegX:
        return blockModels[modelId].parts[pid].west.tintindex;
    case ::PosX:
        return blockModels[modelId].parts[pid].east.tintindex;
    case ::NegY:
        return blockModels[modelId].parts[pid].down.tintindex;
    case ::PosY:
        return blockModels[modelId].parts[pid].up.tintindex;
    case ::NegZ:
        return blockModels[modelId].parts[pid].north.tintindex;
    case ::PosZ:
        return blockModels[modelId].parts[pid].south.tintindex;
    }
}

auto OMModelPrecompiler::queryPartRotationAxis(int modelId, int pid) -> int
{
    return blockModels[modelId].parts[pid].rotateAxis;
}

auto OMModelPrecompiler::queryPartRotationCenter(int modelId, int pid) -> glm::vec3
{
    return blockModels[modelId].parts[pid].rotateOrigin;
}

auto OMModelPrecompiler::queryPartRotationAngle(int modelId, int pid) -> int
{
    return static_cast<float>(blockModels[modelId].parts[pid].rotateAngle + 45) / 22.5f;
}

auto OMModelPrecompiler::querySoild(int modelId) -> bool
{
    return blockModels[modelId].soild;
}

auto OMModelPrecompiler::queryFullBlock(int modelId) -> bool
{
    // Models such as stone/ore variants use a full cube plus an overlay part.
    // A single full-cube part is enough to make the block a full occluder.
    constexpr float eps = 0.001f;

    for (const auto &part : blockModels[modelId].parts)
    {
        if (part.from.x <= eps && part.from.y <= eps && part.from.z <= eps && part.to.x >= 16.0f - eps &&
            part.to.y >= 16.0f - eps && part.to.z >= 16.0f - eps)
        {
            return true;
        }
    }

    return false;
}

auto OMModelPrecompiler::queryFluid(int modelId) -> bool
{
    return blockModels[modelId].fluid;
}

auto OMModelPrecompiler::queryFluidLava(int modelId) -> bool
{
    return blockModels[modelId].fluidLava;
}

auto OMModelPrecompiler::queryFluidFalling(int modelId) -> bool
{
    return blockModels[modelId].fluidFalling;
}
auto OMModelPrecompiler::queryFluidLevel(int modelId) -> uint8_t
{
    return blockModels[modelId].fluidLevel;
}
auto OMModelPrecompiler::queryFluidTex(int modelId) -> int
{
    return blockModels[modelId].fluidTex;
}
auto OMModelPrecompiler::queryWaterlogged(int modelId) -> bool
{
    return blockModels[modelId].waterlogged;
}

auto OMModelPrecompiler::queryFluidSame(int modelId1, int modelId2) -> bool
{
    auto fluidKind = [&](int modelId) -> block::OMBlockFluidType {
        const auto it = fluidModels.find(modelId);
        if (it != fluidModels.end())
        {
            return it->second;
        }
        if (blockModels[modelId].fluid)
        {
            return blockModels[modelId].fluidLava ? block::OMBlockFluidType::FluidLava
                                                  : block::OMBlockFluidType::FluidWater;
        }
        return block::OMBlockFluidType::FluidNone;
    };

    const auto a = fluidKind(modelId1);
    const auto b = fluidKind(modelId2);
    return a != block::OMBlockFluidType::FluidNone && a == b;
}

auto OMModelPrecompiler::queryFluidTexSec(int modelId) -> int
{
    return blockModels[modelId].fluidTexFlow;
}

auto OMModelPrecompiler::queryBlockstateShape(int bsid,
                                              openminecraft::renderer::common::wrap::voxel::OMVoxelShape shape)
    -> openminecraft::renderer::common::wrap::voxel::OMVoxelShape
{
    if (!block::blockStateRegistry.idToRegistry.count(bsid))
    {
        return {};
    }
    const auto &b = block::blockStateRegistry.idToRegistry[bsid];
    auto block = block::blockRegistry.getRegistry(b.block);
    switch (block.type)
    {
    case util::Ok:
        return block.unwrap()->get()->fetchShape(b.state, shape);
    default:
    case util::Err:
        return {};
    }
}

auto OMModelPrecompiler::loadModelPart(OMIdentifier i) -> int
{
    return loadModelPartWithArgs(i, 0, 0, 0, false);
}

// INFO: General rorate function
auto rotateVoxelElement90(const glm::vec3 &from, const glm::vec3 &to, int i) -> std::pair<glm::vec3, glm::vec3>
{
    glm::vec3 corners[8] = {{from.x, from.y, from.z}, {from.x, from.y, to.z}, {from.x, to.y, from.z},
                            {from.x, to.y, to.z},     {to.x, from.y, from.z}, {to.x, from.y, to.z},
                            {to.x, to.y, from.z},     {to.x, to.y, to.z}};

    auto newMin = glm::vec3(16, 16, 16);
    auto newMax = glm::vec3(0, 0, 0);

    for (const auto &p : corners)
    {
        auto centered = p - glm::vec3(8, 8, 8);

        glm::vec3 rotated;
        switch (i)
        {
        case 0:
            rotated = {centered.x, -centered.z, centered.y};
            break;
        case 1:
            rotated = {centered.z, centered.y, -centered.x};
            break;
        case 2:
            rotated = {-centered.y, centered.x, centered.z};
            break;
        }
        auto finalPos = rotated + glm::vec3(8, 8, 8);

        newMin = glm::min(newMin, finalPos);
        newMax = glm::max(newMax, finalPos);
    }

    return {newMin, newMax};
}

static auto rotatePoint90(const glm::vec3 &p, int mode) -> glm::vec3
{
    const auto c = p - glm::vec3(8, 8, 8);
    glm::vec3 r;
    switch (mode)
    {
    case 0:
        r = {c.x, -c.z, c.y};
        break;
    case 1:
        r = {c.z, c.y, -c.x};
        break;
    default:
        r = {-c.y, c.x, c.z};
        break;
    }
    return r + glm::vec3(8, 8, 8);
}

static auto rotateVector90(const glm::vec3 &v, int mode) -> glm::vec3
{
    switch (mode)
    {
    case 0:
        return {v.x, -v.z, v.y};
    case 1:
        return {v.z, v.y, -v.x};
    default:
        return {-v.y, v.x, v.z};
    }
}

// Blockstate x/y/z rotations must also rotate the element-local rotation
// frame. Leaving "axis": "y" untouched while rotating the AABB is what made
// some amethyst clusters (cross model, 45 degrees around Y) appear rotated
// into an unrelated direction.
static void rotateElementRotation(const std::shared_ptr<openminecraft::compiler::json::OMJsonNode> &element, int mode)
{
    auto &map = element->getMap();
    if (!map.count("rotation"))
    {
        return;
    }

    auto &rot = map["rotation"];
    auto &rmap = rot->getMap();
    if (rmap.count("origin"))
    {
        auto &origin = rmap["origin"]->getArray();
        auto p =
            glm::vec3(origin[0]->getNumberFloating(), origin[1]->getNumberFloating(), origin[2]->getNumberFloating());
        p = rotatePoint90(p, mode);
        origin[0] = std::make_shared<openminecraft::compiler::json::OMJsonNodeNumber>(p.x);
        origin[1] = std::make_shared<openminecraft::compiler::json::OMJsonNodeNumber>(p.y);
        origin[2] = std::make_shared<openminecraft::compiler::json::OMJsonNodeNumber>(p.z);
    }

    if (!rmap.count("axis"))
    {
        return;
    }

    const auto axis = rmap["axis"]->getString();
    glm::vec3 axisVector = axis == "x" ? glm::vec3(1, 0, 0) : (axis == "y" ? glm::vec3(0, 1, 0) : glm::vec3(0, 0, 1));
    const auto rotatedAxis = rotateVector90(axisVector, mode);

    std::string newAxis;
    float sign = 1.0f;
    if (std::abs(rotatedAxis.x) > 0.5f)
    {
        newAxis = "x";
        sign = rotatedAxis.x < 0 ? -1.0f : 1.0f;
    }
    else if (std::abs(rotatedAxis.y) > 0.5f)
    {
        newAxis = "y";
        sign = rotatedAxis.y < 0 ? -1.0f : 1.0f;
    }
    else
    {
        newAxis = "z";
        sign = rotatedAxis.z < 0 ? -1.0f : 1.0f;
    }

    rmap["axis"] = std::make_shared<openminecraft::compiler::json::OMJsonNodeString>(newAxis);
    if (sign < 0 && rmap.count("angle"))
    {
        rmap["angle"] =
            std::make_shared<openminecraft::compiler::json::OMJsonNodeNumber>(-rmap["angle"]->getNumberFloating());
    }
}

static auto rotationX(int deg) -> glm::mat3
{
    switch (((deg % 360) + 360) % 360)
    {
    case 90:
        return glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, 0, 1), glm::vec3(0, -1, 0));
    case 180:
        return glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, -1, 0), glm::vec3(0, 0, -1));
    case 270:
        return glm::mat3(glm::vec3(1, 0, 0), glm::vec3(0, 0, -1), glm::vec3(0, 1, 0));
    default:
        return glm::mat3(1.0f);
    }
}

static auto rotationY(int deg) -> glm::mat3
{
    switch (((deg % 360) + 360) % 360)
    {
    case 90:
        return glm::mat3(glm::vec3(0, 0, -1), glm::vec3(0, 1, 0), glm::vec3(1, 0, 0));
    case 180:
        return glm::mat3(glm::vec3(-1, 0, 0), glm::vec3(0, 1, 0), glm::vec3(0, 0, -1));
    case 270:
        return glm::mat3(glm::vec3(0, 0, 1), glm::vec3(0, 1, 0), glm::vec3(-1, 0, 0));
    default:
        return glm::mat3(1.0f);
    }
}

static auto rotationZ(int deg) -> glm::mat3
{
    switch (((deg % 360) + 360) % 360)
    {
    case 90:
        return glm::mat3(glm::vec3(0, 1, 0), glm::vec3(-1, 0, 0), glm::vec3(0, 0, 1));
    case 180:
        return glm::mat3(glm::vec3(-1, 0, 0), glm::vec3(0, -1, 0), glm::vec3(0, 0, 1));
    case 270:
        return glm::mat3(glm::vec3(0, -1, 0), glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
    default:
        return glm::mat3(1.0f);
    }
}

static auto rotationMat(int x, int y, int z) -> glm::mat3
{
    return rotationZ(z) * rotationY(y) * rotationX(x);
}

static inline glm::ivec3 roundIVec(const glm::vec3 &v)
{
    return glm::ivec3(static_cast<int>(std::lround(v.x)), static_cast<int>(std::lround(v.y)),
                      static_cast<int>(std::lround(v.z)));
}

static inline bool ivecEq(const glm::ivec3 &a, const glm::ivec3 &b)
{
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

struct FaceBasis
{
    glm::vec3 n, u, v;
};

static FaceBasis standardBasis(OMModelCullSide side)
{
    switch (side)
    {
    case OMModelCullSide::North:
        return {{0, 0, -1}, {-1, 0, 0}, {0, -1, 0}};
    case OMModelCullSide::South:
        return {{0, 0, 1}, {1, 0, 0}, {0, -1, 0}};
    case OMModelCullSide::East:
        return {{1, 0, 0}, {0, 0, -1}, {0, -1, 0}};
    case OMModelCullSide::West:
        return {{-1, 0, 0}, {0, 0, 1}, {0, -1, 0}};
    case OMModelCullSide::Up:
        return {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}};
    case OMModelCullSide::Down:
        return {{0, -1, 0}, {1, 0, 0}, {0, 0, -1}};
    default:
        return {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
    }
}

static OMModelCullSide sideFromNormal(const glm::vec3 &n)
{
    glm::ivec3 i = roundIVec(n);
    if (ivecEq(i, {0, 0, -1}))
        return OMModelCullSide::North;
    if (ivecEq(i, {0, 0, 1}))
        return OMModelCullSide::South;
    if (ivecEq(i, {1, 0, 0}))
        return OMModelCullSide::East;
    if (ivecEq(i, {-1, 0, 0}))
        return OMModelCullSide::West;
    if (ivecEq(i, {0, 1, 0}))
        return OMModelCullSide::Up;
    if (ivecEq(i, {0, -1, 0}))
        return OMModelCullSide::Down;
    return OMModelCullSide::None;
}

static auto resolveFaceQuarterTurn(OMModelCullSide side, const FaceBasis &target, const glm::vec3 &u1) -> int
{
    const glm::ivec3 ui = roundIVec(u1);
    const glm::ivec3 tu = roundIVec(target.u);
    const glm::ivec3 tv = roundIVec(target.v);

    const int du = ui.x * tu.x + ui.y * tu.y + ui.z * tu.z;
    const int dv = ui.x * tv.x + ui.y * tv.y + ui.z * tv.z;

    if (du == 1)
    {
        return 0;
    }
    if (du == -1)
    {
        return 180;
    }

    // The texture V axis is flipped on the up/down faces, so the
    // U -> target-V mapping runs in the opposite direction there.
    const bool opposite = side == OMModelCullSide::East || side == OMModelCullSide::West;
    if (dv == 1)
    {
        return opposite ? 270 : 90;
    }
    if (dv == -1)
    {
        return opposite ? 90 : 270;
    }
    return 0;
}

OMModelPart rotateModelPart(const OMModelPart &part, int xrot, int yrot, int zrot, bool lockuv)
{
    const glm::mat3 R = rotationMat(xrot, yrot, zrot);
    const glm::vec3 center(8.0f, 8.0f, 8.0f);

    OMModelPart out = part;

    {
        glm::vec3 f = R * (part.from - center) + center;
        glm::vec3 t = R * (part.to - center) + center;
        out.from = glm::min(f, t);
        out.to = glm::max(f, t);
    }

    if (part.rotate)
    {
        out.rotateOrigin = R * (part.rotateOrigin - center) + center;

        if (part.rotateAxis != OMModelAxis::Any)
        {
            glm::vec3 axis(1.0f, 0.0f, 0.0f);
            switch (part.rotateAxis)
            {
            case OMModelAxis::X:
                axis = {1, 0, 0};
                break;
            case OMModelAxis::Y:
                axis = {0, 1, 0};
                break;
            case OMModelAxis::Z:
                axis = {0, 0, 1};
                break;
            default:
                break;
            }

            glm::ivec3 newAxisI = roundIVec(R * axis);

            OMModelAxis newAxis = OMModelAxis::Any;
            int sgn = 1;
            if (ivecEq(newAxisI, {1, 0, 0}))
            {
                newAxis = OMModelAxis::X;
                sgn = 1;
            }
            else if (ivecEq(newAxisI, {-1, 0, 0}))
            {
                newAxis = OMModelAxis::X;
                sgn = -1;
            }
            else if (ivecEq(newAxisI, {0, 1, 0}))
            {
                newAxis = OMModelAxis::Y;
                sgn = 1;
            }
            else if (ivecEq(newAxisI, {0, -1, 0}))
            {
                newAxis = OMModelAxis::Y;
                sgn = -1;
            }
            else if (ivecEq(newAxisI, {0, 0, 1}))
            {
                newAxis = OMModelAxis::Z;
                sgn = 1;
            }
            else if (ivecEq(newAxisI, {0, 0, -1}))
            {
                newAxis = OMModelAxis::Z;
                sgn = -1;
            }

            out.rotateAxis = newAxis;
            out.rotateAngle = part.rotateAngle * sgn;
        }
    }

    out.enableDown = out.enableUp = false;
    out.enableSouth = out.enableNorth = false;
    out.enableWest = out.enableEast = false;

    struct Entry
    {
        OMModelCullSide side;
        const OMModelFace *face;
        bool enabled;
    };
    const Entry entries[6] = {
        {OMModelCullSide::Down, &part.down, part.enableDown},
        {OMModelCullSide::Up, &part.up, part.enableUp},
        {OMModelCullSide::South, &part.south, part.enableSouth},
        {OMModelCullSide::North, &part.north, part.enableNorth},
        {OMModelCullSide::West, &part.west, part.enableWest},
        {OMModelCullSide::East, &part.east, part.enableEast},
    };

    for (const auto &e : entries)
    {
        if (!e.enabled)
            continue;

        FaceBasis b = standardBasis(e.side);
        glm::vec3 n = b.n, u = b.u, v = b.v;

        int r = ((e.face->rotation / 90) % 4 + 4) % 4;
        for (int i = 0; i < r; ++i)
        {
            glm::vec3 un = v;
            glm::vec3 vn = -u;
            u = un;
            v = vn;
        }

        glm::vec3 n1 = R * n;
        OMModelCullSide newSide = sideFromNormal(n1);
        if (newSide == OMModelCullSide::None)
            continue;

        // uvlock keeps the side-face texture in world space. Up/down faces are
        // different: their canonical UV axes don't encode the model's Y
        // rotation, so their basis must follow the model or a 2x9 fence UV is
        // stretched across the rotated long axis.
        const bool keepUvWorld = lockuv && newSide != OMModelCullSide::Up && newSide != OMModelCullSide::Down;
        glm::vec3 u1 = keepUvWorld ? u : R * u;
        glm::vec3 v1 = keepUvWorld ? v : R * v;

        bool mirrorU = false;
        FaceBasis nb = standardBasis(newSide);
        if (!lockuv)
        {
            const float sourceHand = glm::dot(n1, glm::cross(u1, v1));
            const float targetHand = glm::dot(nb.n, glm::cross(nb.u, nb.v));
            if (sourceHand * targetHand < 0.0f)
            {
                u1 = -u1;
                mirrorU = true;
            }
        }
        // With uvlock the unrotated basis is compared against the rotated
        // face, producing the rotation that cancels the blockstate rotation.
        int newRot = resolveFaceQuarterTurn(newSide, nb, u1);

        OMModelFace nf = *e.face;
        nf.rotation = newRot;
        if (mirrorU)
        {
            std::swap(nf.uv0.x, nf.uv1.x);
        }
        if (e.face->cull != OMModelCullSide::None)
        {
            nf.cull = newSide;
        }

        switch (newSide)
        {
        case OMModelCullSide::Down:
            out.down = nf;
            out.enableDown = true;
            break;
        case OMModelCullSide::Up:
            out.up = nf;
            out.enableUp = true;
            break;
        case OMModelCullSide::South:
            out.south = nf;
            out.enableSouth = true;
            break;
        case OMModelCullSide::North:
            out.north = nf;
            out.enableNorth = true;
            break;
        case OMModelCullSide::West:
            out.west = nf;
            out.enableWest = true;
            break;
        case OMModelCullSide::East:
            out.east = nf;
            out.enableEast = true;
            break;
        default:
            break;
        }
    }

    return out;
}

int OMModelPrecompiler::loadModelPartWithArgs(OMIdentifier i, int xrot, int yrot, int zrot, bool lockuv)
{
    logger.info("precompiling {}:{} @ {}, rot {} {} {}, uvlock {}", i.namesp, i.path, modelId, xrot, yrot, zrot,
                lockuv ? "true" : "false");

    modelParts.resize(modelId + 1);
    modelAmbientOcculusion.resize(modelId + 1);
    modelComplex.resize(modelId + 1);

    modelComplex[modelId] = false;
    modelParts[modelId] = {};
    modelPartIdents[i] = modelId;

    auto prem = precompile(i);
    modelAmbientOcculusion[modelId] =
        prem->getMap().count("ambientocclusion") ? prem->getMap()["ambientocclusion"]->getBoolean() : true;

    auto pre = prem->getMap()["elements"];
    if (pre)
    {
        for (auto &p : pre->getArray())
        {
            OMModelPart baked = wrapPart(p);
            baked = rotateModelPart(baked, xrot, yrot, zrot, lockuv);
            modelParts[modelId].emplace_back(baked);
        }
    }

    modelId++;
    return modelId - 1;
}

static auto isNotInteger(std::shared_ptr<json::OMJsonNode> n) -> bool
{
    if (n == nullptr)
    {
        return true;
    }
    return std::abs(n->getNumberFloating() - std::round(n->getNumberFloating())) > 1e-5 || n->getNumberFloating() < 0;
}

auto OMModelPrecompiler::precompile(OMIdentifier name, bool subsitute)
    -> std::shared_ptr<openminecraft::compiler::json::OMJsonNode>
{
    auto modelStream = vfs::fsapi.fsRead(fmt::format("{}/{}/models/{}.json", root, name.namesp, name.path));
    if (modelStream.type == util::Err)
    {
        return std::make_shared<json::OMJsonNodeNull>();
    }
    json::OMJsonAstBuilder bld(std::make_shared<json::OMJsonTokenIter>(modelStream.unwrap()));
    auto document = bld.build();

    if (document->getMap().count("parent"))
    {
        auto sub = precompile(OMIdentifier(document->getMap()["parent"]->getString()), false);
        document->getMap().erase("parent");
        document->merge(sub);
    }

    if (subsitute)
    {
        auto &tex = document->getMap()["textures"]->getMap();

        for (auto &texture : tex)
        {
            if (texture.second->type() == openminecraft::compiler::json::Object)
            {
                texture.second = texture.second->getMap()["sprite"];
            }
        }

        for (auto &texture : tex)
        {
            if (texture.second->getString()[0] == '#' && tex.count(texture.second->getString().substr(1)))
            {
                texture.second = tex[texture.second->getString().substr(1)];
            }
        }

        if (document->getMap().count("elements"))
        {
            for (auto &elem : document->getMap()["elements"]->getArray())
            {
                auto fromn = elem->getMap()["from"]->getArray();
                auto ton = elem->getMap()["to"]->getArray();

                if (isNotInteger(fromn[0]) || isNotInteger(fromn[1]) || isNotInteger(fromn[2]) ||
                    isNotInteger(ton[0]) || isNotInteger(ton[1]) || isNotInteger(ton[2]))
                {
                    modelComplex[modelId] = true;
                }

                if (elem->getMap().count("rotation"))
                {
                    auto origin = elem->getMap()["rotation"]->getMap()["origin"]->getArray();
                    auto angle = elem->getMap()["rotation"]->getMap()["angle"];

                    if (isNotInteger(angle) || isNotInteger(origin[0]) || isNotInteger(origin[1]) ||
                        isNotInteger(origin[2]))
                    {
                        modelComplex[modelId] = true;
                    }
                }

                for (auto &fce : elem->getMap()["faces"]->getMap())
                {
                    auto text = fce.second->getMap()["texture"]->getString();

                    if (text[0] == '#' && tex.count(text.substr(1)))
                    {
                        fce.second->getMap()["texture"] = tex[text.substr(1)];
                    }

                    auto tident = OMIdentifier(fce.second->getMap()["texture"]->getString());
                    textureAtlas.addTexture(tident);
                    auto tsize = textureAtlas.textureSize(tident);
                    if (tsize.x > 16 || tsize.y > 16)
                    {
                        modelComplex[modelId] = true;
                        continue;
                    }

                    if (fce.second->getMap().count("uv"))
                    {
                        auto uv = fce.second->getMap()["uv"]->getArray();

                        if (isNotInteger(uv[0]) || isNotInteger(uv[1]) || isNotInteger(uv[2]) || isNotInteger(uv[3]))
                        {
                            modelComplex[modelId] = true;
                        }
                    }
                }
            }
        }
    }

    return document;
}

auto OMModelPrecompiler::wrapPart(std::shared_ptr<openminecraft::compiler::json::OMJsonNode> part) -> OMModelPart
{
    auto faces = part->getMap()["faces"]->getMap();
    auto from = part->getMap()["from"]->getArray();
    auto to = part->getMap()["to"]->getArray();
    auto ro = part->getMap().count("rotation") ? part->getMap()["rotation"] : nullptr;
    auto fromv = glm::vec3{from[0]->getNumberFloating(), from[1]->getNumberFloating(), from[2]->getNumberFloating()};
    auto tov = glm::vec3{to[0]->getNumberFloating(), to[1]->getNumberFloating(), to[2]->getNumberFloating()};
    auto roCenter = ro ? glm::vec3{static_cast<double>(ro->getMap()["origin"]->getArray()[0]->getNumberFloating()),
                                   static_cast<double>(ro->getMap()["origin"]->getArray()[1]->getNumberFloating()),
                                   static_cast<double>(ro->getMap()["origin"]->getArray()[2]->getNumberFloating())}
                       : glm::vec3{};
    auto roAngleExt =
        glm::vec3(ro && ro->getMap().count("x") ? static_cast<float>(ro->getMap()["x"]->getNumberFloating()) : 0.0f,
                  ro && ro->getMap().count("y") ? static_cast<float>(ro->getMap()["y"]->getNumberFloating()) : 0.0f,
                  ro && ro->getMap().count("z") ? static_cast<float>(ro->getMap()["z"]->getNumberFloating()) : 0.0f);

    return {faces.count("east") ? wrapFace(faces["east"], OMModelCullSide::East, fromv, tov) : OMModelFace(),
            faces.count("east") > 0,
            faces.count("west") ? wrapFace(faces["west"], OMModelCullSide::West, fromv, tov) : OMModelFace(),
            faces.count("west") > 0,
            faces.count("down") ? wrapFace(faces["down"], OMModelCullSide::Down, fromv, tov) : OMModelFace(),
            faces.count("down") > 0,
            faces.count("up") ? wrapFace(faces["up"], OMModelCullSide::Up, fromv, tov) : OMModelFace(),
            faces.count("up") > 0,
            faces.count("south") ? wrapFace(faces["south"], OMModelCullSide::South, fromv, tov) : OMModelFace(),
            faces.count("south") > 0,
            faces.count("north") ? wrapFace(faces["north"], OMModelCullSide::North, fromv, tov) : OMModelFace(),
            faces.count("north") > 0,
            fromv,
            tov,
            part->getMap().count("shade") ? part->getMap()["shade"]->getBoolean() : true,
            ro != nullptr,
            roCenter,
            ro && ro->getMap()["axis"] != nullptr ? fromAxis(ro->getMap()["axis"]->getString()) : (ro ? Any : X),
            ro && ro->getMap()["angle"] != nullptr ? ro->getMap()["angle"]->getNumberFloating() : 0.0,
            roAngleExt};
}

auto OMModelPrecompiler::wrapFace(std::shared_ptr<openminecraft::compiler::json::OMJsonNode> face, OMModelCullSide c,
                                  glm::vec3 from, glm::vec3 to) -> OMModelFace
{
    auto uv = face->getMap().count("uv") ? face->getMap()["uv"] : nullptr;
    glm::vec2 uv0, uv1;
    if (uv)
    {
        uv0 = {std::round(uv->getArray()[0]->getNumberFloating()), std::round(uv->getArray()[1]->getNumberFloating())};
        uv1 = {std::round(uv->getArray()[2]->getNumberFloating()), std::round(uv->getArray()[3]->getNumberFloating())};
    }
    else
    {
        uv0 = {0.0, 0.0};
        uv1 = {0.0, 0.0};
        switch (c)
        {
        case Up:
        case Down:
            uv0 = {from.x, from.z};
            uv1 = {to.x, to.z};
            break;
        case North:
        case South:
            uv0 = {from.x, from.y};
            uv1 = {to.x, to.y};
            break;
        case West:
        case East:
            uv0 = {from.z, from.y};
            uv1 = {to.z, to.y};
            break;
        case None:
        default:
            break;
        }
    }

    auto ident = OMIdentifier(face->getMap()["texture"]->getString());

    return {fromSide(face->getMap().count("cullface") ? face->getMap()["cullface"]->getString() : "none"),
            textureAtlas.subtex.count(ident) == 0 ? textureAtlas.addWideTexture(ident) : textureAtlas.subtex[ident],
            uv0,
            uv1,
            face->getMap().count("rotation") ? static_cast<int>(face->getMap()["rotation"]->getNumber()) : 0,
            textureAtlas.subtex.count(ident) == 0,
            face->getMap().count("tintindex") ? static_cast<int>(face->getMap()["tintindex"]->getNumber()) : -1};
}

auto OMModelPrecompiler::composeModel(std::vector<int> partids, bool soild, bool translucent, bool waterlogged,
                                      bool isSolidRender) -> int
{
    auto &m = blockModels.emplace_back();
    m.soild = soild;
    m.translucent = translucent;
    m.isSolidRender = isSolidRender;
    m.fluid = waterlogged;
    m.fluidFalling = false;
    m.fluidLevel = 0;
    m.fluidTex = textureAtlas.addTexture(OMIdentifier("minecraft:block/water_still"));
    m.waterlogged = waterlogged;
    for (auto i : partids)
    {
        for (auto &mp : modelParts[i])
        {
            m.parts.push_back(mp);
            m.partComplex.push_back(modelComplex[i]);
            m.partAmbientOcculusion.push_back(modelAmbientOcculusion[i]);
        }
    }

    fluidModels[blockModels.size() - 1] =
        waterlogged ? block::OMBlockFluidType::FluidWater : block::OMBlockFluidType::FluidNone;
    return blockModels.size() - 1;
}

auto OMModelPrecompiler::composeFluidModel(OMIdentifier ident, block::OMBlockFluidType fluidType, bool translucent,
                                           bool falling, uint8_t level) -> int
{
    // Both the texture and the "same fluid" grouping are determined by fluidType:
    // Waterlogged blocks (e.g. bubble_column) tagged FluidWater reuse water's texture and join water's group.
    const std::string fluidName = fluidType == block::OMBlockFluidType::FluidLava ? "lava" : "water";

    auto &m = blockModels.emplace_back();
    m.soild = false;
    m.translucent = translucent;
    m.fluid = true;
    m.fluidLava = fluidType == block::OMBlockFluidType::FluidLava;
    m.fluidFalling = falling;
    m.fluidLevel = level;
    m.fluidTex = textureAtlas.addTexture(OMIdentifier("minecraft:block/" + fluidName + "_still"));
    m.fluidTexFlow = textureAtlas.addWideTexture(OMIdentifier("minecraft:block/" + fluidName + "_flow"));
    m.waterlogged = false;

    fluidModels[blockModels.size() - 1] = fluidType;

    return blockModels.size() - 1;
}
} // namespace openminecraft::shell::data
