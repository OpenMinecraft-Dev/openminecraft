#include <utility>
#include <cmath>
#include <algorithm>

#include "openminecraft/renderer/common/demiurge/node/om_demiurge_textsdf.hpp"
#include "glm/common.hpp"
#include "openminecraft/renderer/common/demiurge/om_demiurge_geometry.hpp"
#include "openminecraft/renderer/common/demiurge/om_demiurge_srgb.hpp"
#include "openminecraft/renderer/common/demiurge/om_demiurge_rendererhandler.hpp"

namespace openminecraft::renderer::common::demiurge::node
{
OMDemiurgeTextSdfNode::OMDemiurgeTextSdfNode(geom::OMFontSet *f) : set(std::move(f))
{
}
OMDemiurgeTextSdfNode::~OMDemiurgeTextSdfNode() = default;

auto OMDemiurgeTextSdfNode::syncLayout() -> void
{
    if (stylesStorage.isModified())
    {
        shapeResult = set->shape(stylesStorage.get<std::string>("text", ""));
        auto b = set->bound(shapeResult);
        auto th = stylesStorage.get<int>("textHeight", 12);

        glyphTop = 0.0f;
        glyphBottom = 0.0f;
        if (!shapeResult.empty())
        {
            glyphTop = shapeResult.front().position.y;
            glyphBottom = shapeResult.front().position.y + shapeResult.front().size.y;
            for (const auto &g : shapeResult)
            {
                glyphTop = std::min(glyphTop, g.position.y);
                glyphBottom = std::max(glyphBottom, g.position.y + g.size.y);
            }
        }

        const float padding = 1.0f;
        const float topOverflow = std::max(0.0f, -glyphTop);
        stylesStorage.putLayout("minWidth", std::ceil(b.x * th) + padding * 2.0f);
        stylesStorage.putLayout("minHeight", std::ceil((glyphBottom + topOverflow) * th) + padding * 2.0f);
    }
    OMDemiurgeNode::syncLayout();
}

auto OMDemiurgeTextSdfNode::submit(OMDemiurgeRendererHandler *handler, uint32_t depth) -> void
{
    this->handler = handler;
    if (stylesStorage.isModified())
    {
        auto layoutBound = stylesStorage.get<OMDemiurgeRect>("layoutBound", OMDemiurgeRect{});

        auto text = stylesStorage.get<std::string>("text", "");
        auto &s = shapeResult;
        auto ch = handler->fetchFontChannel(set);

        if (s.size() > glyphIds.size())
        {
            while (s.size() != glyphIds.size())
            {
                glyphIds.push_back(ch->request(depth));
            }
        }
        else if (s.size() < glyphIds.size())
        {
            while (s.size() != glyphIds.size())
            {
                ch->remove(glyphIds.back());
                glyphIds.pop_back();
            }
        }

        auto th = stylesStorage.get<int>("textHeight", 12);
        const float opacity = fetchOpacity();
        const auto textScale = stylesStorage.get<glm::vec2>("scale", glm::vec2(1.0f));
        const glm::vec2 textCenter(layoutBound.x + layoutBound.width * 0.5f, layoutBound.y + layoutBound.height * 0.5f);

        for (int i = 0; i < s.size(); ++i)
        {
            auto t = ch->temporary(glyphIds[i]);
            t->color = genLinear(stylesStorage.get<int>("color", 0));
            t->color.a *= opacity;
            const float topOverflow = std::max(0.0f, -glyphTop);
            const glm::vec2 glyphPos(layoutBound.x + s[i].position.x * th,
                                     layoutBound.y + (s[i].position.y + topOverflow) * th + 1.0f);
            const glm::vec2 glyphSize(s[i].size.x * th, s[i].size.y * th);
            const glm::vec2 glyphCenter = glyphPos + glyphSize * 0.5f;
            const glm::vec2 scaledCenter = textCenter + (glyphCenter - textCenter) * textScale;

            t->position = {scaledCenter.x - glyphSize.x * 0.5f, scaledCenter.y - glyphSize.y * 0.5f, glyphSize.x,
                           glyphSize.y};
            t->scale = textScale;
            t->depth = depth;
            t->factor = stylesStorage.get<float>("factor", 0.025f);
            t->glyphIndex = ch->storeGlyph(s[i]);
        }

        stylesStorage.solve();
    }

    if (!glyphIds.empty())
    {
        auto clip = resolveClipBound();
        auto ch = handler->fetchFontChannel(set);

        for (auto id : glyphIds)
        {
            handler->applyClip(*ch, id, clip);
        }
    }

    for (auto c : children)
    {
        c->submit(handler, c->isLayerOverlay() ? overlayLayer(depth + 1) : depth + 1);
    }
}

auto OMDemiurgeTextSdfNode::remove() -> void
{
    if (handler != nullptr)
    {
        for (auto r : glyphIds)
        {
            handler->fetchFontChannel(set)->remove(r);
        }
    }

    // Elements were removed from the channel; drop their ids so a later
    // invalidate()+submit requests fresh ones instead of reusing dead slots.
    glyphIds.clear();
    handler = nullptr;
    stylesStorage.invalidate();

    for (auto c : children)
    {
        c->remove();
    }
}
} // namespace openminecraft::renderer::common::demiurge::node
