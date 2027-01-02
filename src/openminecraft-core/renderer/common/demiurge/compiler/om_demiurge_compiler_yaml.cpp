#include "openminecraft/renderer/common/demiurge/compiler/om_demiurge_compiler_yaml.hpp"
#include "yaml-cpp/node/parse.h"
#include <iostream>
#include <istream>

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
    std::cout << node["id"].as<std::string>() << std::endl;
    std::cout << node["type"].as<std::string>() << std::endl;
    return {"", nullptr};
}
} // namespace openminecraft::renderer::common::demiurge::compiler