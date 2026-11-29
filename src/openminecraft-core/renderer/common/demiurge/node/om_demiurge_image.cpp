#include "openminecraft/renderer/common/demiurge/node/om_demiurge_image.hpp"
#include "openminecraft/renderer/common/demiurge/om_demiurge_srgb.hpp"
#include "openminecraft/renderer/common/om_renderer_texture.hpp"
#include "openminecraft/renderer/common/demiurge/om_demiurge_rendererhandler.hpp"
#define GLM_ENABLE_EXPERIMENTAL
#include "glm/gtx/quaternion.hpp"

namespace openminecraft::renderer::common::demiurge::node
{
OMDemiurgeImageNode::OMDemiurgeImageNode(std::string textureTag)
{
    this->textureTag = std::move(textureTag);
}

OMDemiurgeImageNode::~OMDemiurgeImageNode() = default;

auto OMDemiurgeImageNode::submit(OMDemiurgeRendererHandler *handler, uint32_t depth) -> void
{
    if (imageId == -1)
    {
        imageId = handler->image.request(depth);
        this->handler = handler;
        handler->image.textures[imageId] = textureTag;
        goto update;
    }
    if (stylesStorage.isModified())
    {
    update:
        auto layoutBound = stylesStorage.get<OMDemiurgeRect>("layoutBound", OMDemiurgeRect{});
        auto t = handler->image.temporary(imageId);
        t->color = genLinear(stylesStorage.get<int>("color", 0));
        t->color.a *= fetchOpacity();
        t->position = {layoutBound.x, layoutBound.y, layoutBound.width, layoutBound.height};
        t->depth = depth;
        t->factor = stylesStorage.get<float>("factor", 2.0f);
        t->radius = stylesStorage.get<glm::vec4>("radius", {0, 0, 0, 0});
        t->fillMode = static_cast<float>(
            stylesStorage.get<node::OMDemiurgeImageFillType>("fill", node::OMDemiurgeImageFillType::Cover));
        t->scale = stylesStorage.get<glm::vec2>("scale", glm::vec2(1.0f));

        glm::vec3 defaultNormal = glm::vec3(0.0f, 0.0f, 1.0f);
        glm::vec3 targetNormal = glm::normalize(stylesStorage.get<glm::vec3>("rotationPivot", {0.0f, 0.0f, 1.0f}));
        auto selfRotation = stylesStorage.get<float>("rotation", 0.0f);

        glm::quat normalAlign = glm::rotation(defaultNormal, targetNormal);
        glm::quat spinRotation = glm::angleAxis(selfRotation, targetNormal);

        t->rotation = spinRotation * normalAlign;

        stylesStorage.solve();
    }

    handler->applyClip(handler->image, imageId, resolveClipBound());

    for (auto c : children)
    {
        c->submit(handler, c->isLayerOverlay() ? overlayLayer(depth + 1) : depth + 1);
    }
}
auto OMDemiurgeImageNode::remove() -> void
{
    if (imageId != -1)
    {
        handler->image.remove(imageId);
        handler->image.textures.erase(imageId);

        imageId = -1;
        handler = nullptr;
    }

    for (auto c : children)
    {
        c->remove();
    }
}
} // namespace openminecraft::renderer::common::demiurge::node
