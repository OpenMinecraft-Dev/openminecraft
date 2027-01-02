#ifndef OM_DEMIURGE_COMPILER_YAML_HPP
#define OM_DEMIURGE_COMPILER_YAML_HPP

#include <istream>
#include <memory>
#include <string>
#include "openminecraft/renderer/common/demiurge/om_demiurge_node.hpp"
#include "yaml-cpp/node/node.h"
#include "yaml-cpp/yaml.h"

namespace openminecraft::renderer::common::demiurge::compiler
{
class OMDemiurgeCompilerYAML
{
  public:
    OMDemiurgeCompilerYAML(std::istream *document);

    auto buildNode() -> std::pair<std::string, std::shared_ptr<OMDemiurgeNode>>;

  private:
    auto buildNode(YAML::Node) -> std::pair<std::string, std::shared_ptr<OMDemiurgeNode>>;
    YAML::Node parsedNode;
};
} // namespace openminecraft::renderer::common::demiurge::compiler

#endif