#ifndef OM_BLOCKSTATE_RESOLVER_HPP
#define OM_BLOCKSTATE_RESOLVER_HPP

#include "openminecraft-shell/data/block/om_block.hpp"
#include "openminecraft-shell/data/block/om_blockstate.hpp"
#include "openminecraft-shell/data/om_identifier.hpp"
#include "openminecraft-shell/data/om_model_precompiler.hpp"
#include "openminecraft/compiler/json/om_compiler_ast_json.hpp"
#include "openminecraft/log/om_log_common.hpp"
#include <memory>
#include <unordered_map>
#include <vector>

namespace openminecraft::shell::data::block
{
class OMBlockStateResolver
{
  public:
    OMBlockStateResolver(std::string root, OMModelPrecompiler &compiler)
        : root(root), compiler(compiler), logger("OMBlockStateResolver", this)
    {
    }
    ~OMBlockStateResolver() = default;

    void resolve(OMIdentifier);
    void buildModel(OMIdentifier, OMBlockState state);
    auto fetchModel(OMIdentifier, OMBlockState state, int = 0) const -> int;
    auto fetchModelVariantCount(OMIdentifier, OMBlockState state) const -> size_t;

  private:
    void resolveModel(OMIdentifier, std::shared_ptr<compiler::json::OMJsonNode>);
    auto identFrom(std::shared_ptr<compiler::json::OMJsonNode>) -> OMBlockModelIdentifier;

    std::unordered_map<OMIdentifier, std::unordered_map<OMBlockState, std::vector<int>>> states;
    std::unordered_map<OMIdentifier, std::shared_ptr<compiler::json::OMJsonNode>> resolverCache;
    std::unordered_map<OMIdentifier, std::unordered_map<OMBlockModelIdentifier, int>> requiredModels;

    std::string root;
    OMModelPrecompiler &compiler;
    log::OMLogger logger;
};
} // namespace openminecraft::shell::data::block

#endif