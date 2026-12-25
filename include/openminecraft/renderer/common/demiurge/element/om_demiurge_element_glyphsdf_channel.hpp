#ifndef OM_DEMIURGE_ELEMENT_GLYPHSDF_CHANNEL_HPP
#define OM_DEMIURGE_ELEMENT_GLYPHSDF_CHANNEL_HPP

#include "openminecraft/geom/om_fontset.hpp"
#include "openminecraft/renderer/common/demiurge/element/om_demiurge_element_quad_channel.hpp"
#include "openminecraft/renderer/common/demiurge/element/om_demiurge_element_glyphsdf.hpp"
#include "openminecraft/renderer/common/om_renderer_buffer.hpp"
#include <unordered_map>
#include <vector>
namespace openminecraft::renderer::common::demiurge::element
{
class OMDemiurgeGlyphSdfChannel : public OMDemiurgeQuadChannel<OMDemiurgeElementGlyphSdf>
{
  public:
    OMDemiurgeGlyphSdfChannel(OMRenderer *renderer, std::function<void()> f, geom::OMFontSet *set)
        : OMDemiurgeQuadChannel(renderer, f), fontSet(set)
    {
        static std::atomic<uint64_t> counter = 0;
        baseGlyphTag = "demiurge.glyphsdf.glyph." + std::to_string(++counter);
    }
    virtual ~OMDemiurgeGlyphSdfChannel() = default;

    void init(const std::string &uniformTag, const std::string &targetTag) override;
    void destroy() override
    {
        if (glyphBuffer)
        {
            renderer->unregisterBuffer(glyphBuffer.getTag());
            glyphBuffer = openminecraft::renderer::common::OMRendererBufferRef();
        }
        OMDemiurgeQuadChannel::destroy();
    }

    auto storeGlyph(geom::OMFontSetShapeResult) -> int;

  private:
    geom::OMFontSet *fontSet;
    openminecraft::renderer::common::OMRendererBufferRef glyphBuffer;
    std::string glyphTag;
    std::string baseGlyphTag;
    uint64_t glyphGeneration = 0;

    std::unordered_map<uint64_t, uint32_t> glyphOffsets = {};
    std::vector<uint32_t> glyphData = {};
};
} // namespace openminecraft::renderer::common::demiurge::element

#endif
