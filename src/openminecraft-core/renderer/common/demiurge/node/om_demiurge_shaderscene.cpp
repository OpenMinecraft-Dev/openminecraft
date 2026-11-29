#include "openminecraft/renderer/common/demiurge/node/om_demiurge_shaderscene.hpp"
#include "openminecraft/renderer/common/demiurge/om_demiurge_rendererhandler.hpp"

namespace openminecraft::renderer::common::demiurge::node
{
OMDemiurgeShaderSceneNode::OMDemiurgeShaderSceneNode(std::string shader) : shader(std::move(shader))
{
}

OMDemiurgeShaderSceneNode::~OMDemiurgeShaderSceneNode() = default;

auto OMDemiurgeShaderSceneNode::submit(OMDemiurgeRendererHandler *handler, uint32_t depth) -> void
{
    bool created = false;

    if (sceneId == -1)
    {
        sceneId = handler->shaderScene.request(depth);
        this->handler = handler;

        handler->shaderScene.bindShader(sceneId, shader);

        created = true;
    }

    if (created || stylesStorage.isModified())
    {
        auto layoutBound = stylesStorage.get<OMDemiurgeRect>("layoutBound", OMDemiurgeRect{});

        auto *t = handler->shaderScene.temporary(sceneId);
        t->position = {layoutBound.x, layoutBound.y, layoutBound.width, layoutBound.height};
        t->depth = depth;
        t->scale = stylesStorage.get<glm::vec2>("scale", glm::vec2(1.0f));

        stylesStorage.solve();
    }

    handler->applyClip(handler->shaderScene, sceneId, resolveClipBound());

    for (auto c : children)
    {
        c->submit(handler, c->isLayerOverlay() ? overlayLayer(depth + 1) : depth + 1);
    }
}

auto OMDemiurgeShaderSceneNode::remove() -> void
{
    if (sceneId != -1)
    {
        handler->shaderScene.remove(sceneId);

        sceneId = -1;
        handler = nullptr;
    }

    for (auto c : children)
    {
        c->remove();
    }
}
} // namespace openminecraft::renderer::common::demiurge::node
