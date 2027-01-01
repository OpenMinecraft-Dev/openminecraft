#ifndef OM_DEBUG_RENDERER_HPP
#define OM_DEBUG_RENDERER_HPP

#include "openminecraft/geom/om_fontset.hpp"
#include "openminecraft/renderer/common/animation/om_animation_value.hpp"
#include "openminecraft/renderer/common/basics/om_camera.hpp"
#include "openminecraft/renderer/common/demiurge/node/controls/om_demiurge_textinput.hpp"
#include "openminecraft/renderer/common/demiurge/om_demiurge_node.hpp"
#include "openminecraft/renderer/common/demiurge/node/om_demiurge_svg.hpp"
#include "openminecraft/renderer/common/om_renderer_handler.hpp"
#include "openminecraft/renderer/common/demiurge/om_demiurge_rendererhandler.hpp"
#include "openminecraft/renderer/common/wrap/voxel/om_renderer_voxel_objects.hpp"
#include "openminecraft/renderer/common/om_renderer_texture.hpp"
#include <array>
#include <cmath>
#include <chrono>
#include <functional>
#include <string>
#include <vector>

namespace openminecraft::shell::renderer
{
constexpr std::array<int, 16> DebugColors = {
    (int)0xF9FFFFFF, (int)0xF9801DFF, (int)0xC74EBDFF, 0x3AB3DAFF, (int)0xFED83DFF, (int)0x80C71FFF,
    (int)0xF38BAAFF, 0x474F52FF,      (int)0x9D9D97FF, 0x169C9CFF, (int)0x8932B8FF, 0x3C44AAFF,
    (int)0x835432FF, 0x5E7C16FF,      (int)0xB02E26FF, 0x1D1D21FF,
};

class OMDebugRenderer : public openminecraft::renderer::common::OMRendererHandler
{
  public:
    OMDebugRenderer(openminecraft::renderer::OMRenderer *renderer,
                    openminecraft::renderer::common::event::OMEventBusWrap &);
    virtual ~OMDebugRenderer() override;

    void execute(std::string cmd);

    void submitTasks() override;
    void beforeFrame(openminecraft::util::OMTicker &ticker) override;
    void afterFrame(openminecraft::util::OMTicker &ticker) override;

    auto getUlpf(float s) -> float
    {
        if (s == 0.0)
        {
            return 0.0f;
        }

        int exp;
        std::frexp(s, &exp);
        return std::ldexp(1.0, exp - 1 - 23);
    }
    auto getUlp(double s) -> double
    {
        if (s == 0.0)
        {
            return 0.0;
        }

        int exp;
        std::frexp(s, &exp);
        return std::ldexp(1.0, exp - 1 - 52);
    }

    std::shared_ptr<openminecraft::renderer::common::demiurge::OMDemiurgeNode> node, fpsTextNode, posTextNode,
        povTextNode, tickNode, chunkInfoNode, compilerQueueNode;
    std::shared_ptr<openminecraft::renderer::common::demiurge::OMDemiurgeNode> vState, vcState, vfState, vtState,
        vtcState, vtfState;
    std::array<std::shared_ptr<openminecraft::renderer::common::demiurge::OMDemiurgeNode>, 6> layerPercentNodes;
    std::shared_ptr<openminecraft::renderer::common::demiurge::OMDemiurgeRendererHandler> internal;
    std::shared_ptr<openminecraft::geom::OMFontSet> fontset;
    std::vector<std::shared_ptr<openminecraft::renderer::common::demiurge::OMDemiurgeNode>> sectorNodes = {},
                                                                                            textNodes = {};
    std::shared_ptr<openminecraft::renderer::common::demiurge::OMDemiurgeNode> commandInput, logText;
    std::vector<float> frameTimes = {};
    uint64_t lastCompiledChunks = 0;
    uint64_t compiledChunksPerSecond = 0;
    std::chrono::steady_clock::time_point lastCompiledRateTime = std::chrono::steady_clock::now();
    openminecraft::renderer::OMRenderer *renderer;
    openminecraft::renderer::common::basics::OMCamera *camera;

    std::function<int()> gameTickFetch;
    std::function<std::pair<uint32_t, uint32_t>()> chunkFetch;
    std::function<uint64_t()> compilerQueueFetch;
    std::function<std::pair<uint32_t, uint32_t>()> compilerWorkerFetch;
    std::function<uint64_t()> compiledChunksFetch;
    std::function<openminecraft::renderer::common::wrap::voxel::OMVoxelLayerStats()> overdrawFetch;

    auto getTex() -> openminecraft::renderer::common::OMRendererTexture *
    {
        return internal->middleTarget->colorTexture();
    }

    std::vector<std::string> logBuffer;
    bool logDirty = false;
    void addLog(std::string);
    openminecraft::renderer::common::event::OMEventBusWrap &bus;
};
} // namespace openminecraft::shell::renderer

#endif