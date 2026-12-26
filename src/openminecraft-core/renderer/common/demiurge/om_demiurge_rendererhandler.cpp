#include "openminecraft/renderer/common/demiurge/om_demiurge_rendererhandler.hpp"
#include "openminecraft/renderer/common/demiurge/node/controls/om_demiurge_tooltip.hpp"
#include "openminecraft/renderer/common/demiurge/om_demiurge_layer.hpp"
#include <vector>
#include <typeinfo>
#include "openminecraft/geom/om_fontset.hpp"
#include "openminecraft/geom/om_svg_structure.hpp"
#include "openminecraft/renderer/common/basics/om_vertex_format.hpp"
#include "openminecraft/renderer/common/demiurge/element/om_demiurge_element_channel.hpp"
#include "openminecraft/renderer/common/demiurge/element/om_demiurge_element_roundedrect_channel.hpp"
#include "openminecraft/renderer/common/demiurge/element/om_demiurge_element_textsdf_channel.hpp"
#include "openminecraft/renderer/common/om_renderer_buffer.hpp"
#include "openminecraft/renderer/common/om_renderer_pipeline.hpp"
#include "openminecraft/renderer/common/om_renderer_shader.hpp"
#include "openminecraft/renderer/common/om_renderer_texture.hpp"
#include "openminecraft/renderer/common/wrap/om_renderer_temptarget.hpp"
#include "openminecraft/renderer/om_renderer_layer.hpp"
#include <array>
#include <chrono>
#include <memory>
#include <string>
#include <unordered_map>

namespace openminecraft::renderer::common::demiurge
{
OMDemiurgeRendererHandler::OMDemiurgeRendererHandler(OMRenderer *renderer, std::shared_ptr<OMDemiurgeNode> n)
    : OMRendererHandler(renderer), renderer(renderer), rect(renderer, [&]() -> void { recordTask(); }),
      roundedRect(renderer, [&]() -> void { recordTask(); }), image(renderer, [&]() -> void { recordTask(); }),
      sector(renderer, [&]() -> void { recordTask(); }), svg(renderer, [&]() -> void { recordTask(); }),
      shaderScene(renderer, [&]() -> void { recordTask(); }), logger("OMDemiurgeRendererHandler", this)
{
    tag = "demiurge";
    node = n;

    uniformBuffer = openminecraft::renderer::common::OMRendererBufferRef(
        renderer, "demiurge.uniform." + std::to_string(openminecraft::renderer::common::nextObjectTagId()));
    renderer->registerBuffer(uniformBuffer.getTag(), Uniform, sizeof(float) * 2);

    auto ext = renderer->getExtent();
    middleTarget = new wrap::OMRendererTempTarget(renderer, "demiurge.middle");
    middleTarget->construct(ext);

    rect.init(uniformBuffer.getTag(), middleTarget->targetTagName());
    roundedRect.init(uniformBuffer.getTag(), middleTarget->targetTagName());
    image.init(uniformBuffer.getTag(), middleTarget->targetTagName());
    sector.init(uniformBuffer.getTag(), middleTarget->targetTagName());
    svg.init(uniformBuffer.getTag(), middleTarget->targetTagName());
    shaderScene.init(uniformBuffer.getTag(), middleTarget->targetTagName());

    auto markStructureDirty = [this]() { structureDirty = true; };
    rect.structureChanged = markStructureDirty;
    roundedRect.structureChanged = markStructureDirty;
    image.structureChanged = markStructureDirty;
    sector.structureChanged = markStructureDirty;
    svg.structureChanged = markStructureDirty;
    shaderScene.structureChanged = markStructureDirty;

    basics::OMVertexFormat simp;
    simp.nextGroup()->decideStruct();
}

OMDemiurgeRendererHandler::~OMDemiurgeRendererHandler()
{
    rect.destroy();
    roundedRect.destroy();
    image.destroy();
    sector.destroy();
    svg.destroy();
    shaderScene.destroy();
    for (auto &p : fonts)
    {
        p.second->destroy();
    }
    for (auto &p : glyphBuilders)
    {
        p.second->destroy();
    }

    delete middleTarget;
}

auto OMDemiurgeRendererHandler::fetchFontChannel(geom::OMFontSet *s)
    -> std::shared_ptr<element::OMDemiurgeTextSdfChannel>
{
    if (fonts.count(s))
    {
        return fonts[s];
    }

    auto c = std::make_shared<element::OMDemiurgeTextSdfChannel>(this->renderer, [&]() -> void { recordTask(); }, s);
    c->structureChanged = [this]() { structureDirty = true; };
    c->reserve(2048);
    c->init(uniformBuffer.getTag(), middleTarget->targetTagName());
    fonts[s] = c;
    return c;
}

auto OMDemiurgeRendererHandler::fetchGlyphChannel(geom::OMFontSet *s)
    -> std::shared_ptr<element::OMDemiurgeGlyphSdfChannel>
{
    if (glyphBuilders.count(s))
    {
        return glyphBuilders[s];
    }

    auto c = std::make_shared<element::OMDemiurgeGlyphSdfChannel>(this->renderer, [&]() -> void { recordTask(); }, s);
    c->structureChanged = [this]() { structureDirty = true; };
    c->reserve(2048);
    c->init(uniformBuffer.getTag(), middleTarget->targetTagName());
    glyphBuilders[s] = c;
    return c;
}

void OMDemiurgeRendererHandler::submitTasks()
{
    middleTarget->construct(renderer->getExtent());

    auto ext = renderer->getLogicalExtent() / renderer->getUiScale();
    uniformBuffer->updateData(std::array<float, 2>{ext.x, ext.y}.data());

    renderer->createTask("demiurgeui_compose_" + name);
    recordTask(true);
}

auto OMDemiurgeRendererHandler::currentLayerBounds() -> LayerBounds
{
    LayerBounds bounds;
    bounds.maxLayer = rect.maxLayer();
    bounds.maxOverlayLayer = rect.maxLayer(true);
    bounds.hasOverlay = rect.hasLayerGroup(true);

    auto includeMax = [&](auto &channel) {
        bounds.maxLayer = std::max(bounds.maxLayer, channel.maxLayer());
        bounds.maxOverlayLayer = std::max(bounds.maxOverlayLayer, channel.maxLayer(true));
        bounds.hasOverlay = bounds.hasOverlay || channel.hasLayerGroup(true);
    };

    includeMax(roundedRect);
    includeMax(image);
    includeMax(sector);
    includeMax(svg);
    includeMax(shaderScene);

    for (auto &p : fonts)
    {
        includeMax(*p.second);
    }
    for (auto &p : glyphBuilders)
    {
        includeMax(*p.second);
    }

    return bounds;
}

void OMDemiurgeRendererHandler::recordTask(bool resize)
{
    auto task = renderer->fetchTask("demiurgeui_compose_" + name);
    if (!task)
    {
        return;
    }
    task->beginDebugTag("demiurgeui_compose_" + name)->target(middleTarget->target());

    const auto bounds = currentLayerBounds();
    const uint32_t maxLayer = bounds.maxLayer;
    const uint32_t maxOverlayLayer = bounds.maxOverlayLayer;
    const bool hasOverlay = bounds.hasOverlay;
    recordedLayerBounds = bounds;

    // Normal layers first.
    for (uint32_t layer = 0; layer <= maxLayer; ++layer)
    {
        rect.submitTask(task, layer);
        roundedRect.submitTask(task, layer);
        image.submitTask(task, layer);
        sector.submitTask(task, layer);
        svg.submitTask(task, layer);
        shaderScene.submitTask(task, layer);

        for (auto &p : fonts)
        {
            p.second->submitTask(task, layer);
        }
        for (auto &p : glyphBuilders)
        {
            p.second->submitTask(task, layer);
        }
    }

    // Overlay group: highest bit set, separate max, always after normal layers.
    if (hasOverlay)
    {
        for (uint32_t layer = 0; layer <= maxOverlayLayer; ++layer)
        {
            const uint32_t overlay = overlayLayer(layer);

            rect.submitTask(task, overlay);
            roundedRect.submitTask(task, overlay);
            image.submitTask(task, overlay);
            sector.submitTask(task, overlay);
            svg.submitTask(task, overlay);
            shaderScene.submitTask(task, overlay);

            for (auto &p : fonts)
            {
                p.second->submitTask(task, overlay);
            }
            for (auto &p : glyphBuilders)
            {
                p.second->submitTask(task, overlay);
            }
        }
    }
    task->endDebugTag()->finish();
    if (!resize)
    {
        renderer->taskRecreate("demiurgeui_compose_" + name);
    }
}

void OMDemiurgeRendererHandler::beforeFrame(openminecraft::util::OMTicker &ticker)
{
    if (stopTick)
    {
        return;
    }

    auto ext = renderer->getLogicalExtent() / renderer->getUiScale();

    {
        util::OMTickerScope s(ticker, tag + ".beforeFrame.flushDeferred");
        node->flushDeferredActions();
    }
    {
        util::OMTickerScope s(ticker, tag + ".beforeFrame.tooltip");
        ::openminecraft::renderer::common::demiurge::node::controls::OMDemiurgeTooltip::instance().update(node);
    }
    {
        util::OMTickerScope s(ticker, tag + ".beforeFrame.layout");
        node->layout(fit ? YGUndefined : ext.x, fit ? YGUndefined : ext.y);
    }
    {
        util::OMTickerScope s(ticker, tag + ".beforeFrame.hover");
        node->refreshHover();
    }
    {
        util::OMTickerScope s(ticker, tag + ".beforeFrame.submit");
        node->submit(this, 0);
    }
    {
        util::OMTickerScope s(ticker, tag + ".beforeFrame.updateNodes");
        node->update();
    }
    {
        util::OMTickerScope s(ticker, tag + ".beforeFrame.flushDeferredAfter");
        node->flushDeferredActions();
    }

    if (structureDirty)
    {
        util::OMTickerScope s(ticker, tag + ".beforeFrame.recordStructure");
        structureDirty = false;
        recordTask();
    }

    {
        util::OMTickerScope s(ticker, tag + ".beforeFrame.recordLayers");
        // Opening a dialog or selector can introduce a new layer group / higher
        // layer index after the task was recorded. Re-record before presenting so
        // the new overlay is actually included in the command list.
        const auto bounds = currentLayerBounds();
        if (bounds.maxLayer != recordedLayerBounds.maxLayer ||
            bounds.maxOverlayLayer != recordedLayerBounds.maxOverlayLayer ||
            bounds.hasOverlay != recordedLayerBounds.hasOverlay)
        {
            recordTask();
        }
    }

    {
        util::OMTickerScope s(ticker, tag + ".beforeFrame.upload");
        rect.update();
        roundedRect.update();
        image.update();
        sector.update();
        svg.update();
        shaderScene.update();
        for (auto &p : fonts)
        {
            p.second->update();
        }
        for (auto &p : glyphBuilders)
        {
            p.second->update();
        }
    }
}

void OMDemiurgeRendererHandler::afterFrame(openminecraft::util::OMTicker &ticker)
{
    if (stopTick)
    {
        return;
    }

    // Scissor commands are baked into the recorded task; re-record when a clip
    // rectangle changed (layout moved) so the clip follows the node.
    if (clipDirty)
    {
        util::OMTickerScope s(ticker, tag + ".afterFrame.recordClip");
        clipDirty = false;
        recordTask();
    }
}
} // namespace openminecraft::renderer::common::demiurge
