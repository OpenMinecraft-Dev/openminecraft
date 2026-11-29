#ifndef OM_DEMIURGE_SECTOR_HPP
#define OM_DEMIURGE_SECTOR_HPP

#include "openminecraft/renderer/common/demiurge/om_demiurge_node.hpp"
#include "openminecraft/renderer/common/animation/om_animation_value.hpp"
namespace openminecraft::renderer::common::demiurge::node
{
class OMDemiurgeSectorNode : public OMDemiurgeNode
{
  public:
    OMDemiurgeSectorNode();
    virtual ~OMDemiurgeSectorNode();

    auto submit(OMDemiurgeRendererHandler *handler, uint32_t depth) -> void override;
    auto remove() -> void override;

    void animateAngles(float begin, float end, float seconds = 0.35f);
    animation::OMAnimationValue<float> animatedBeginAngle{0.0f};
    animation::OMAnimationValue<float> animatedEndAngle{0.0f};
    animation::OMAnimationValue<float> animatedOpacity{1.0f};

  private:
    int sectorId = -1;
    bool useAnimatedAngles = false;
    OMDemiurgeRendererHandler *handler = nullptr;
};
} // namespace openminecraft::renderer::common::demiurge::node

#endif
