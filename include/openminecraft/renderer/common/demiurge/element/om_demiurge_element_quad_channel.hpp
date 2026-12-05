#ifndef OM_DEMIURGE_ELEMENT_QUAD_CHANNEL_HPP
#define OM_DEMIURGE_ELEMENT_QUAD_CHANNEL_HPP

#include "openminecraft/renderer/common/basics/om_vertex_format.hpp"
#include "openminecraft/renderer/common/demiurge/element/om_demiurge_element_channel.hpp"
#include "openminecraft/renderer/om_renderer_layer.hpp"
#include "openminecraft/renderer/common/om_renderer_pipeline.hpp"
#include "openminecraft/renderer/common/om_renderer_resource_set.hpp"
#include "openminecraft/renderer/common/om_renderer_object_ref.hpp"
#include <functional>
#include <iostream>
#include <utility>
namespace openminecraft::renderer::common::demiurge::element
{
template <typename T> class OMDemiurgeQuadChannel : public OMDemiurgeChannel<T>
{
  public:
    OMDemiurgeQuadChannel(OMRenderer *renderer, std::function<void()> recreate)
        : renderer(renderer), recreation(std::move(recreate))
    {
        instanceTag = "demiurge.quad." + std::to_string(openminecraft::renderer::common::nextObjectTagId());
    }
    ~OMDemiurgeQuadChannel() = default;

    auto destroy() -> void override
    {
        if (instanceBuffer)
        {
            renderer->unregisterBuffer(instanceBuffer.getTag());
            instanceBuffer = openminecraft::renderer::common::OMRendererBufferRef();
        }
        delete resources;
        resources = nullptr;
        delete pipeline;
    }

    auto init(const std::string &uniformTag, const std::string &targetTag) -> void override
    {
        initPipeline(openminecraft::renderer::common::OMRendererBufferRef(renderer, uniformTag),
                     openminecraft::renderer::common::OMRendererRenderTargetRef(renderer, targetTag), true);
    }

    auto submitTask(OMRendererTask *task, uint32_t layer) -> void override
    {
        if (instanceBuffer->length < this->bufferSize())
        {
            const std::string newTag = instanceTag + ".g" + std::to_string(++instanceGeneration);
            auto ninstanceBuffer = openminecraft::renderer::common::OMRendererBufferRef(renderer, newTag);
            renderer->registerBuffer(newTag, InstanceData, this->bufferSize(), OMBufferLocation::Host);
            instanceBuffer->copyTo(ninstanceBuffer);

            renderer->unregisterBuffer(instanceBuffer.getTag());
            instanceBuffer = ninstanceBuffer;
        }

        auto sameClip = [](const std::optional<OMDemiurgeRect> &a, const std::optional<OMDemiurgeRect> &b) -> bool {
            if (a.has_value() != b.has_value())
            {
                return false;
            }

            if (!a.has_value())
            {
                return true;
            }

            return a->x == b->x && a->y == b->y && a->width == b->width && a->height == b->height;
        };

        auto flush = [&](int end, int start, const std::optional<OMDemiurgeRect> &clip) -> void {
            applyClipScissor(task, clip);
            task->pipeline(pipeline)
                ->resourceSet(resources)
                ->vertexBufferInstanced({instanceBuffer}, start)
                ->drawInstance(6, end - start, start);
        };

        // Sort overlay instances by their 15-bit z-order before batching.
        // Normal UI is entirely z-order 0, so this preserves its existing order.
        const auto order = this->layerDrawOrder(layer);
        bool inDraw = false;
        int start = 0;
        int last = -1;
        uint32_t currentZ = 0;
        std::optional<OMDemiurgeRect> currentClip;

        for (int i : order)
        {
            const uint32_t z = layerZOrder(this->objects[i].depth);
            auto clip = this->fetchClip(i);
            const bool contiguous = inDraw && i == last + 1 && z == currentZ && sameClip(clip, currentClip);

            if (inDraw && !contiguous)
            {
                flush(last + 1, start, currentClip);
                inDraw = false;
            }

            if (!inDraw)
            {
                start = i;
                currentZ = z;
                currentClip = clip;
                inDraw = true;
            }

            last = i;
        }

        if (inDraw)
        {
            flush(last + 1, start, currentClip);
        }
    }

    // Applies a per-instance clip rect through the task's dynamic scissor.
    auto applyClipScissor(OMRendererTask *task, int index) -> void
    {
        applyClipScissor(task, this->fetchClip(index));
    }

    // Clip rects are stored in target pixels (converted by the renderer handler),
    // so they can be applied to the scissor directly.
    auto applyClipScissor(OMRendererTask *task, const std::optional<OMDemiurgeRect> &clip) -> void
    {
        if (clip.has_value())
        {
            task->setScissor(clip->x, clip->y, clip->width, clip->height);
        }
        else
        {
            const auto ext = renderer->getExtent();
            task->setScissor(0.0f, 0.0f, static_cast<float>(ext.x), static_cast<float>(ext.y));
        }
    }

    auto update() -> void override
    {
        if (instanceBuffer->length < this->bufferSize() || this->lastCount != this->objects.size())
        {
            this->lastCount = this->objects.size();
            recreation();
            return;
        }

        this->dirtyIter([&](int begin, int length) -> void {
            instanceBuffer->updateDataPart(&this->objects[begin], begin * sizeof(T), length * sizeof(T));
        });
    }

  protected:
    // Shared pipeline construction for all Demiurge quad channels; with writeColor = false the channel only writes
    // depth, producing no writes to the color attachment.
    // Reallocate the instance buffer (the old object is unregistered from the registry)
    auto resetInstanceBuffer(uint64_t size) -> void
    {
        if (instanceBuffer)
        {
            renderer->unregisterBuffer(instanceBuffer.getTag());
        }

        const std::string tag = instanceTag + ".g" + std::to_string(++instanceGeneration);
        instanceBuffer = openminecraft::renderer::common::OMRendererBufferRef(renderer, tag);
        renderer->registerBuffer(tag, InstanceData, size, OMBufferLocation::Host);
    }

    auto initPipeline(OMRendererBuffer *uniform, OMRendererRenderTarget *target, bool writeColor) -> void
    {
        resetInstanceBuffer(8);

        pipeline = renderer->createPipeline()
                       ->input(UniformBuffer)
                       ->inputName("ScreenData")
                       ->output(target)
                       ->shader(frgShader)
                       ->shader(vtxShader)
                       ->format(format)
                       ->blendFunc({SrcAlpha, OneMinusSrcAlpha, One, OneMinusSrcAlpha})
                       ->blend(true)
                       ->depth(true, true)
                       ->depthOp(LessOrEqual)
                       ->writeColor(writeColor)
                       ->buildN();
        resources = pipeline->createResourceSet();
        resources->bindInput(0, uniform);
    }

    OMRenderer *renderer;
    std::function<void()> recreation;
    basics::OMVertexFormat format;

    openminecraft::renderer::common::OMRendererBufferRef instanceBuffer;
    std::string instanceTag;
    uint64_t instanceGeneration = 0;

    OMRendererPipeline *pipeline;
    OMRendererResourceSet *resources = nullptr;
    std::shared_ptr<OMShader> vtxShader, frgShader;
};
} // namespace openminecraft::renderer::common::demiurge::element

#endif
