#include "openminecraft-shell/data/block/om_blockstate_resolver.hpp"
#include "openminecraft-shell/data/block/om_block.hpp"
#include "openminecraft-shell/data/block/om_block_registry.hpp"
#include "openminecraft-shell/data/block/om_blockstate.hpp"
#include "openminecraft-shell/data/om_identifier.hpp"
#include "openminecraft/compiler/json/om_compiler_ast_json.hpp"
#include "openminecraft/util/om_util_result.hpp"
#include "openminecraft/vfs/om_vfs_base.hpp"
#include "openminecraft/compiler/json/om_compiler_ast_builder_json.hpp"
#include <iostream>
#include <memory>
#include <vector>

using namespace openminecraft::compiler;

namespace openminecraft::shell::data::block
{
auto OMBlockStateResolver::identFrom(std::shared_ptr<compiler::json::OMJsonNode> node) -> OMBlockModelIdentifier
{
    OMIdentifier ident(node->getMap()["model"]->getString());
    int xrot = node->getMap().count("x") ? node->getMap()["x"]->getNumber() : 0;
    int yrot = node->getMap().count("y") ? node->getMap()["y"]->getNumber() : 0;
    int zrot = node->getMap().count("z") ? node->getMap()["z"]->getNumber() : 0;
    bool uvlock = node->getMap().count("uvlock") ? node->getMap()["uvlock"]->getBoolean() : false;
    return {ident, xrot, yrot, zrot, uvlock};
}
void OMBlockStateResolver::resolveModel(OMIdentifier id, std::shared_ptr<compiler::json::OMJsonNode> node)
{
    auto i = identFrom(node);
    if (requiredModels[id].count(i))
    {
        return;
    }
    requiredModels[id][i] = compiler.loadModelPartWithArgs(i.location, i.xrot, i.yrot, i.zrot, i.uvlock);
}
void OMBlockStateResolver::resolve(OMIdentifier ident)
{
    auto blk0 = blockRegistry.getRegistry(ident);
    states[ident].clear();
    requiredModels[ident].clear();

    std::shared_ptr<OMBlock> blk = nullptr;

    switch (blk0.type)
    {
    case util::Ok:
        blk = *blk0.unwrap();
        break;
    case util::Err:
        return;
    }

    if (blk->fluid)
    {
        return;
    }

    auto blockstateStream = vfs::fsapi.fsRead(fmt::format("{}/{}/blockstates/{}.json", root, ident.namesp, ident.path));
    if (blockstateStream.type == util::Err)
    {
        return;
    }
    json::OMJsonAstBuilder bld(std::make_shared<json::OMJsonTokenIter>(blockstateStream.unwrap()));
    auto document = bld.build();

    if (document->getMap().count("variants"))
    {
        for (auto &l : document->getMap()["variants"]->getMap())
        {
            if (l.second->type() == openminecraft::compiler::json::Object)
            {
                resolveModel(ident, l.second);
            }
            else
            {
                for (auto &lp : l.second->getArray())
                {
                    resolveModel(ident, lp);
                }
            }
        }
    }
    else if (document->getMap().count("multipart"))
    {
        for (auto &l : document->getMap()["multipart"]->getArray())
        {
            auto &apply = l->getMap()["apply"];
            if (apply->type() == openminecraft::compiler::json::Object)
            {
                resolveModel(ident, apply);
            }
            else
            {
                for (auto &lp : apply->getArray())
                {
                    resolveModel(ident, lp);
                }
            }
        }
    }
    resolverCache[ident] = document;
}

static auto caseCheck(OMBlockState &bs, std::shared_ptr<json::OMJsonNode> node) -> bool
{
    if (!node)
        return true;

    if (node->type() != json::Object)
        return true;

    for (auto &st : node->getMap())
    {
        if (st.first == "AND")
        {
            if (st.second->type() == json::Array)
            {
                for (auto &p : st.second->getArray())
                    if (!caseCheck(bs, p))
                        return false;
            }
            else
            {
                if (!caseCheck(bs, st.second))
                    return false;
            }
        }
        else if (st.first == "OR")
        {
            bool any_match = false;
            if (st.second->type() == json::Array)
            {
                for (auto &p : st.second->getArray())
                    if (caseCheck(bs, p))
                    {
                        any_match = true;
                        break;
                    }
            }
            else
            {
                any_match = caseCheck(bs, st.second);
            }
            if (!any_match)
                return false;
        }
        else
        {
            if (!bs.properties.count(st.first))
                return false;

            std::string target;
            if (st.second->type() == openminecraft::compiler::json::String)
            {
                target = st.second->getString();
            }
            else if (st.second->type() == openminecraft::compiler::json::Primitive)
            {
                target = st.second->getBoolean() ? "true" : "false";
            }
            else if (st.second->type() == openminecraft::compiler::json::Number)
            {
                target = st.second->getNumber();
            }

            auto pos = target.find('|');
            if (pos != std::string::npos)
            {
                return target.find(bs.properties[st.first]) != std::string::npos;
            }
            else
            {
                if (bs.properties[st.first] != target)
                    return false;
            }
        }
    }
    return true;
}

auto OMBlockStateResolver::fetchModel(OMIdentifier ident, OMBlockState state, int variant) const -> int
{
    // This is called concurrently from all chunk compiler threads. Never use
    // operator[] here: it inserts an empty entry and can race with another
    // worker while the unordered_map rehashes, which silently returns model 0
    // and drops faces.
    auto identIt = states.find(ident);
    if (identIt == states.end())
    {
        return 0;
    }

    auto stateIt = identIt->second.find(state);
    if (stateIt == identIt->second.end() || stateIt->second.empty())
    {
        return 0;
    }

    auto &m = stateIt->second;
    return m[variant % m.size()];
}

auto OMBlockStateResolver::fetchModelVariantCount(OMIdentifier ident, OMBlockState state) const -> size_t
{
    auto identIt = states.find(ident);
    if (identIt == states.end())
    {
        return 0;
    }
    auto stateIt = identIt->second.find(state);
    return stateIt == identIt->second.end() ? 0 : stateIt->second.size();
}

void OMBlockStateResolver::buildModel(OMIdentifier ident, OMBlockState state)
{
    auto blk0 = blockRegistry.getRegistry(ident);

    std::shared_ptr<OMBlock> blk = nullptr;

    switch (blk0.type)
    {
    case util::Ok:
        blk = *blk0.unwrap();
        break;
    case util::Err:
        return;
    }

    auto &st = state;
    const bool isSolidRender = blk->isSolidRender && ident.path.find("leaves") == std::string::npos;

    if (states[ident].count(st))
    {
        return;
    }

    if (blk->fluid)
    {
        // 26.3: bit3 of level is the falling flag; the low 3 bits are the fluid level
        const int rawLevel = st.properties.count("level") ? std::stoi(st.properties["level"]) : 0;

        states[ident][st].emplace_back(compiler.composeFluidModel(ident, blk->fluidType, blk->translucent,
                                                                  rawLevel >= 8, static_cast<uint8_t>(rawLevel & 7)));
        return;
    }

    if (resolverCache[ident]->getMap().count("variants"))
    {
        for (auto &var : resolverCache[ident]->getMap()["variants"]->getMap())
        {
            auto bs = OMBlockState(var.first);
            for (auto &k : bs.properties)
            {
                if (st.properties[k.first] != k.second)
                {
                    goto next;
                }
            }
            {
                if (var.second->type() == openminecraft::compiler::json::Object)
                {
                    auto i = compiler.composeModel(
                        {requiredModels[ident][identFrom(var.second)]}, blk->soild, blk->translucent,
                        st.properties.count("waterlogged") ? st.properties["waterlogged"] == "true" : false,
                        isSolidRender);
                    states[ident][st].emplace_back(i);
                    return;
                }
                else
                {
                    for (auto &lp : var.second->getArray())
                    {
                        auto i = compiler.composeModel(
                            {requiredModels[ident][identFrom(lp)]}, blk->soild, blk->translucent,
                            st.properties.count("waterlogged") ? st.properties["waterlogged"] == "true" : false,
                            isSolidRender);
                        states[ident][st].emplace_back(i);
                    }
                    return;
                }
            }
        next:
            continue;
        }
    }
    else if (resolverCache[ident]->getMap().count("multipart"))
    {
        std::vector<int> ids = {};
        for (auto &l : resolverCache[ident]->getMap()["multipart"]->getArray())
        {
            if (!caseCheck(st, l->getMap().count("when") ? l->getMap()["when"] : nullptr))
            {
                continue;
            }

            auto &apply = l->getMap()["apply"];
            if (apply->type() == openminecraft::compiler::json::Object)
            {
                ids.emplace_back(requiredModels[ident][identFrom(apply)]);
            }
            else
            {
                for (auto &lp : apply->getArray())
                {
                    ids.emplace_back(requiredModels[ident][identFrom(lp)]);
                }
            }
        }

        auto i = compiler.composeModel(
            ids, blk->soild, blk->translucent,
            st.properties.count("waterlogged") ? st.properties["waterlogged"] == "true" : false, isSolidRender);
        states[ident][st].emplace_back(i);
        return;
    }
}
} // namespace openminecraft::shell::data::block