
#include "openminecraft/renderer/common/demiurge/node/om_demiurge_sector.hpp"
#include "openminecraft/renderer/common/animation/om_animation_easing.hpp"
#include "openminecraft/renderer/common/demiurge/om_demiurge_geometry.hpp"
#include "openminecraft/renderer/common/demiurge/om_demiurge_srgb.hpp"
#include "openminecraft/renderer/common/demiurge/om_demiurge_rendererhandler.hpp"
#define GLM_ENABLE_EXPERIMENTAL
#include "glm/gtx/quaternion.hpp"

namespace openminecraft::renderer::common::demiurge::node
{
OMDemiurgeSectorNode::OMDemiurgeSectorNode() = default;

void OMDemiurgeSectorNode::animateAngles(float begin, float end, float seconds)
{
    animatedBeginAngle.setTo(0.0f);
    animatedEndAngle.setTo(0.0f);
    animatedBeginAngle.animateTo(begin, animation::easeOutCubic<float>, seconds);
    animatedEndAngle.animateTo(end, animation::easeOutCubic<float>, seconds);
    animatedOpacity.setTo(0.0f);
    animatedOpacity.animateTo(1.0f, animation::easeOutCubic<float>, seconds);
    useAnimatedAngles = true;
}
OMDemiurgeSectorNode::~OMDemiurgeSectorNode() = default;

auto OMDemiurgeSectorNode::submit(OMDemiurgeRendererHandler *handler, uint32_t depth) -> void
{
    if (sectorId == -1)
    {
        sectorId = handler->sector.request(depth);
        this->handler = handler;
        goto update;
    }
    if (stylesStorage.isModified() || useAnimatedAngles)
    {
    update:
        auto layoutBound = stylesStorage.get<OMDemiurgeRect>("layoutBound", OMDemiurgeRect{});
        auto t = handler->sector.temporary(sectorId);
        t->color = genLinear(stylesStorage.get<int>("color", 0));
        t->color.a *= fetchOpacity() * animatedOpacity.get();
        t->position = {layoutBound.x, layoutBound.y, layoutBound.width, layoutBound.height};
        t->depth = depth;
        t->factor = stylesStorage.get<float>("factor", 2.0f);
        t->scale = stylesStorage.get<glm::vec2>("scale", glm::vec2(1.0f));
        t->beginAngle = useAnimatedAngles ? animatedBeginAngle.get() : stylesStorage.get<float>("beginAngle", 0.0f);
        t->endAngle = useAnimatedAngles ? animatedEndAngle.get() : stylesStorage.get<float>("endAngle", 3.1415926 / 2);

        glm::vec3 defaultNormal = glm::vec3(0.0f, 0.0f, 1.0f);
        glm::vec3 targetNormal = glm::normalize(stylesStorage.get<glm::vec3>("rotationPivot", {0.0f, 0.0f, 1.0f}));
        auto selfRotation = stylesStorage.get<float>("rotation", 0.0f);

        glm::quat normalAlign = glm::rotation(defaultNormal, targetNormal);
        glm::quat spinRotation = glm::angleAxis(selfRotation, targetNormal);

        t->rotation = spinRotation * normalAlign;

        stylesStorage.solve();
    }

    handler->applyClip(handler->sector, sectorId, resolveClipBound());

    for (auto c : children)
    {
        c->submit(handler, c->isLayerOverlay() ? overlayLayer(depth + 1) : depth + 1);
    }
}

auto OMDemiurgeSectorNode::remove() -> void
{
    if (sectorId != -1)
    {
        handler->sector.remove(sectorId);
        sectorId = -1;
        handler = nullptr;
    }

    for (auto c : children)
    {
        c->remove();
    }
}
} // namespace openminecraft::renderer::common::demiurge::node
