#include "openminecraft/renderer/common/demiurge/compiler/om_demiurge_compiler_yaml.hpp"
#include "openminecraft/binary/om_bin_hash.hpp"
#include "openminecraft/renderer/common/demiurge/node/container/om_demiurge_pane.hpp"
#include "yaml-cpp/node/parse.h"
#include <iostream>
#include <istream>
#include <memory>

namespace openminecraft::renderer::common::demiurge::compiler
{
OMDemiurgeCompilerYAML::OMDemiurgeCompilerYAML(std::istream *document)
{
    parsedNode = YAML::Load(*document)[0];
}

auto OMDemiurgeCompilerYAML::buildNode() -> std::pair<std::string, std::shared_ptr<OMDemiurgeNode>>
{
    return buildNode(parsedNode);
}
auto OMDemiurgeCompilerYAML::buildNode(YAML::Node node) -> std::pair<std::string, std::shared_ptr<OMDemiurgeNode>>
{
    auto id = node["id"].as<std::string>();
    std::shared_ptr<OMDemiurgeNode> target;

    using namespace binary::hash;
    switch (hash_compile_time(node["type"].as<std::string>().c_str()))
    {
    case "OMDemiurgePane"_hash: {
        target = std::make_shared<node::container::OMDemiurgePane>();
        for (const auto &child : node["children"])
        {
            auto sub = buildNode(child);
            if (sub.second)
            {
                target->mount(sub.second, sub.first);
            }
        }
        break;
    }
    default:
        break;
    }
    return {id, target};
}
} // namespace openminecraft::renderer::common::demiurge::compiler