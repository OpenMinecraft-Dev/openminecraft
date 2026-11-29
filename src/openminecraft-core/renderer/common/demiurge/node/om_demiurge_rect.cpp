#include "openminecraft/renderer/common/demiurge/node/om_demiurge_rect.hpp"
#include "openminecraft/renderer/common/demiurge/om_demiurge_geometry.hpp"
#include "openminecraft/renderer/common/demiurge/om_demiurge_srgb.hpp"
#include "openminecraft/renderer/common/demiurge/om_demiurge_rendererhandler.hpp"
#define GLM_ENABLE_EXPERIMENTAL
#include "glm/gtx/quaternion.hpp"

namespace openminecraft::renderer::common::demiurge::node
{
OMDemiurgeRectNode::OMDemiurgeRectNode() = default;
OMDemiurgeRectNode::~OMDemiurgeRectNode() = default;

auto OMDemiurgeRectNode::submit(OMDemiurgeRendererHandler *handler, uint32_t depth) -> void
{
    if (rectId == -1)
    {
        rectId = handler->roundedRect.request(depth);
        this->handler = handler;
        goto update;
    }
    if (stylesStorage.isModified())
    {
    update:
        auto layoutBound = stylesStorage.get<OMDemiurgeRect>("layoutBound", OMDemiurgeRect{});
        auto t = handler->roundedRect.temporary(rectId);
        // Controls whose color is driven by animation publish it as an internal
        // style (prefixed `internal.`) so the public `color` style is not
        // silently overwritten every frame.
        const int rectColor = stylesStorage.has("internal.color") ? stylesStorage.get<int>("internal.color", 0)
                                                                  : stylesStorage.get<int>("color", 0);
        t->color = genLinear(rectColor);
        t->color.a *= fetchOpacity();
        t->position = {layoutBound.x, layoutBound.y, layoutBound.width, layoutBound.height};
        t->depth = depth;
        t->factor = stylesStorage.get<float>("factor", 2.0f);
        t->scale = stylesStorage.get<glm::vec2>("scale", glm::vec2(1.0f));
        t->radius = stylesStorage.get<glm::vec4>("radius", {0, 0, 0, 0});
        t->clipPosition = stylesStorage.get<glm::vec4>("clip", glm::vec4(0.0f));
        t->clipRadius = stylesStorage.get<float>("clipRadius", 0.0f);

        glm::vec3 defaultNormal = glm::vec3(0.0f, 0.0f, 1.0f);
        glm::vec3 targetNormal = glm::normalize(stylesStorage.get<glm::vec3>("rotationPivot", {0.0f, 0.0f, 1.0f}));
        auto selfRotation = stylesStorage.get<float>("rotation", 0.0f);

        glm::quat normalAlign = glm::rotation(defaultNormal, targetNormal);
        glm::quat spinRotation = glm::angleAxis(selfRotation, targetNormal);

        t->rotation = spinRotation * normalAlign;

        stylesStorage.solve();
    }

    handler->applyClip(handler->roundedRect, rectId, resolveClipBound());

    for (auto c : children)
    {
        c->submit(handler, c->isLayerOverlay() ? overlayLayer(depth + 1) : depth + 1);
    }
}

auto OMDemiurgeRectNode::remove() -> void
{
    if (rectId != -1)
    {
        handler->roundedRect.remove(rectId);
        rectId = -1;
        handler = nullptr;
    }

    for (auto c : children)
    {
        c->remove();
    }
}
} // namespace openminecraft::renderer::common::demiurge::node
