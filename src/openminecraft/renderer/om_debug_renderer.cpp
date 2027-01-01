#include "openminecraft-shell/renderer/om_debug_renderer.hpp"
#include <algorithm>
#include <fstream>
#include <functional>
#include "openminecraft-shell/data/block/om_blockstate_registry.hpp"
#include "openminecraft-shell/om_application.hpp"
#include "openminecraft/renderer/common/animation/om_animation_easing.hpp"
#include "openminecraft/renderer/common/demiurge/node/controls/om_demiurge_button.hpp"
#include "openminecraft/renderer/common/demiurge/node/container/om_demiurge_pane.hpp"
#include "openminecraft/renderer/common/demiurge/node/controls/om_demiurge_textinput.hpp"
#include "openminecraft/renderer/common/demiurge/node/om_demiurge_rect.hpp"
#include "openminecraft/renderer/common/demiurge/node/controls/om_demiurge_label.hpp"
#include "openminecraft/renderer/common/demiurge/om_demiurge_geometry.hpp"
#include "openminecraft/util/om_util_ticker_debug.hpp"
#include "openminecraft/vfs/om_vfs_base.hpp"
#include "openminecraft/vm/os/om_hardware.hpp"
#include <array>
#include <chrono>
#include <memory>
#include <string>

using namespace openminecraft::renderer;
using namespace openminecraft;
using namespace openminecraft::renderer::common::demiurge;
using namespace openminecraft::renderer::common;

namespace openminecraft::shell::renderer
{
static constexpr float debugCrosshairSize = 18.0f;
static constexpr const char *debugCrosshairPath = "M 7 0 H 9 V 7 H 16 V 9 H 9 V 16 H 7 V 9 H 0 V 7 H 7 Z";
static inline auto fromBytes(uint64_t l) -> std::string
{
    if (l < 1024)
    {
        return fmt::format("{} B", l);
    }
    if (l < 1024 * 1024)
    {
        return fmt::format("{:.2f} KB", static_cast<double>(l) / 1024);
    }
    if (l < 1024 * 1024 * 1024)
    {
        return fmt::format("{:.2f} MB", static_cast<double>(l) / 1024 / 1024);
    }
    if (l < 1024ull * 1024 * 1024 * 1024)
    {
        return fmt::format("{:.2f} GB", static_cast<double>(l) / 1024 / 1024 / 1024);
    }
    return fmt::format("{:.2f} TB", static_cast<double>(l) / 1024 / 1024 / 1024 / 1024);
}
OMDebugRenderer::OMDebugRenderer(OMRenderer *renderer, openminecraft::renderer::common::event::OMEventBusWrap &bus)
    : OMRendererHandler(renderer)
{
    tag = "debug";
    this->renderer = renderer;

    fontset = std::make_shared<geom::OMFontSet>();

    auto rawfile2 = vfs::fsfetch("/bootassets/openminecraft-renderer/font/MapleMono-NF-Regular.ttf");
    fontset->fontList.push_back(std::make_shared<geom::OMFont>(*rawfile2.get()));

    auto button = std::make_shared<node::controls::OMDemiurgeButton>(fontset.get());
    button->setOnClick([&]() {
        event::OMEvent e;
        e.type = event::Custom;
        e.custom.flag = EventMainScreenOpen;
        bus.handle(event::Custom, e);
    });
    button->setBackgroundColor({0.17f, 0.17f, 0.20f, 1.0f});

    auto tickerDump = std::make_shared<node::controls::OMDemiurgeButton>(fontset.get());
    tickerDump->setOnClick([]() { openminecraft::util::OMTickerDebugger::requestDump(); });
    tickerDump->setBackgroundColor({0.17f, 0.17f, 0.20f, 1.0f});
    tickerDump->style("animationSpeed", 1.0f)->style("label", "Dump Ticker");

    chunkInfoNode = std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get());
    chunkInfoNode->style({{"color", (int)0xffcccccc}, {"text", "-- chunks / -- rendered"}, {"textHeight", 14}});
    compilerQueueNode = std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get());
    compilerQueueNode->style({{"color", (int)0xffcccccc}, {"text", "Compiler queue: --"}, {"textHeight", 14}});

    for (auto &layerPercentNode : layerPercentNodes)
    {
        layerPercentNode = std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get());
        layerPercentNode->style({{"color", (int)0xff55ff55}, {"text", "(--)"}, {"textHeight", 14}});
    }

    std::shared_ptr<demiurge::OMDemiurgeNode> operationsPanel;
    std::shared_ptr<demiurge::OMDemiurgeNode> chunkStatsPanel;

    node = std::make_shared<node::OMDemiurgePane>()
               ->mount(std::make_shared<node::OMDemiurgePane>()
                           ->style({
                               {"position", OMDemiurgePosition::Absolute},
                               {"top", 0_px},
                               {"left", 0_px},
                               {"width", OMDemiurgeSize::fill()},
                               {"height", OMDemiurgeSize::fill()},
                               {"justifyContent", OMDemiurgeAlign::FlexEnd},
                               {"alignItems", OMDemiurgeAlign::FlexEnd},
                           })
                           ->mount(std::make_shared<node::controls::OMDemiurgeTextInput>(fontset.get())
                                       ->style({
                                           {"width", OMDemiurgeSize::fill()},
                                           {"height", OMDemiurgeSize::pixels(30)},
                                           {"color", (int)0xffffffff},
                                           {"factor", 0.08f},
                                       })))
               ->mount(std::make_shared<node::OMDemiurgePane>()
                           ->style({
                               {"position", OMDemiurgePosition::Absolute},
                               {"top", 0_px},
                               {"left", 0_px},
                               {"width", OMDemiurgeSize::fill()},
                               {"height", OMDemiurgeSize::fill()},
                               {"justifyContent", OMDemiurgeAlign::Center},
                               {"alignItems", OMDemiurgeAlign::Center},
                           })
                           ->mount(std::make_shared<node::OMDemiurgeSvgNode>()->style({
                               {"width", OMDemiurgeSize::pixels(debugCrosshairSize)},
                               {"height", OMDemiurgeSize::pixels(debugCrosshairSize)},
                               {"svgSize", glm::vec2(16.0f, 16.0f)},
                               {"svgPath", std::string(debugCrosshairPath)},
                               {"color", (int)0xffffffff},
                               {"factor", 0.08f},
                           })))
               ->mount(
                   std::make_shared<node::OMDemiurgePane>()
                       ->style({
                           {"position", OMDemiurgePosition::Absolute},
                           {"flexDirection", Row},
                           {"justifyContent", OMDemiurgeAlign::SpaceBetween},
                           {"width", OMDemiurgeSize::fill()},
                           {"height", OMDemiurgeSize::fill()},
                           {"alignItems", OMDemiurgeAlign::FlexStart},
                       })
                       ->mount(
                           std::make_shared<node::OMDemiurgePane>()
                               ->style({
                                   {"flexDirection", Column},
                                   {"width", OMDemiurgeSize::fit()},
                                   {"height", OMDemiurgeSize::fit()},
                                   {"alignItems", OMDemiurgeAlign::FlexStart},
                               })
                               ->mount(std::make_shared<node::OMDemiurgeRectNode>()
                                           ->style({
                                               {"color", (int)0x2c2c3433},
                                               {"flexDirection", Column},
                                               {"flexGap", 5_px},
                                               {"width", OMDemiurgeSize::fit()},
                                               {"height", OMDemiurgeSize::fit()},
                                               {"radius", glm::vec4(5.0f)},
                                               {"margin", std::array<OMDemiurgeSize, 4>{10_px, 10_px, 10_px, 10_px}},
                                               {"border", OMDemiurgeEdgeInsets{10, 10, 10, 10}},
                                           })
                                           ->mount(std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get())
                                                       ->style({
                                                           {"color", (int)0x00d4ffff},
                                                           {"text", fmt::format("OpenMinecraft {}-{}", OM_VERSION,
                                                                                OM_VERSION_CHANNEL)},
                                                           {"textHeight", 16},
                                                       }))
                                           ->mount(std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get())
                                                       ->style({
                                                           {"color", (int)0xffffffff},
                                                           {"text", "\"virtual testing world\""},
                                                           {"textHeight", 14},
                                                       }))
                                           ->mount(std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get())
                                                       ->style({
                                                           {"color", (int)0xffffffff},
                                                           {"text", ""},
                                                           {"textHeight", 14},
                                                       })
                                                       ->store(fpsTextNode))
                                           ->mount(std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get())
                                                       ->style({
                                                           {"color", (int)0xffffffff},
                                                           {"text", ""},
                                                           {"textHeight", 14},
                                                       })
                                                       ->store(posTextNode))
                                           ->mount(std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get())
                                                       ->style({
                                                           {"color", (int)0xffffffff},
                                                           {"text", ""},
                                                           {"textHeight", 14},
                                                       })
                                                       ->store(povTextNode))
                                           ->mount(std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get())
                                                       ->style({
                                                           {"color", (int)0xffffffff},
                                                           {"text", ""},
                                                           {"textHeight", 14},
                                                       })
                                                       ->store(tickNode)))
                               ->mount(std::make_shared<node::OMDemiurgeRectNode>()
                                           ->style({
                                               {"color", (int)0x2c2c3433},
                                               {"flexDirection", Column},
                                               {"flexGap", 5_px},
                                               {"width", OMDemiurgeSize::fit()},
                                               {"height", OMDemiurgeSize::fit()},
                                               {"radius", glm::vec4(5.0f)},
                                               {"margin", std::array<OMDemiurgeSize, 4>{10_px, 10_px, 10_px, 10_px}},
                                               {"border", OMDemiurgeEdgeInsets{10, 10, 10, 10}},
                                           })
                                           ->mount(std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get())
                                                       ->style({
                                                           {"color", (int)0x00d4ffff},
                                                           {"text", "Operations"},
                                                           {"textHeight", 16},
                                                       }))
                                           ->store(operationsPanel)
                                           ->mount(button->style("animationSpeed", 1.0f)->style("label", "Main Menu"))))
                       ->mount(
                           std::make_shared<node::OMDemiurgePane>()
                               ->style({
                                   {"flexDirection", Column},
                                   {"width", OMDemiurgeSize::fit()},
                                   {"height", OMDemiurgeSize::fit()},
                                   {"alignItems", OMDemiurgeAlign::FlexEnd},
                               })
                               ->mount(std::make_shared<node::OMDemiurgeRectNode>()
                                           ->style({
                                               {"color", (int)0x2c2c3433},
                                               {"flexDirection", Column},
                                               {"flexGap", 5_px},
                                               {"width", OMDemiurgeSize::fit()},
                                               {"height", OMDemiurgeSize::fit()},
                                               {"radius", glm::vec4(5.0f)},
                                               {"margin", std::array<OMDemiurgeSize, 4>{10_px, 10_px, 10_px, 10_px}},
                                               {"border", OMDemiurgeEdgeInsets{10, 10, 10, 10}},
                                               {"alignItems", OMDemiurgeAlign::FlexEnd},
                                           })
                                           ->mount(std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get())
                                                       ->style({
                                                           {"color", (int)0x00d4ffff},
                                                           {"text", "Hardware/software stats"},
                                                           {"textHeight", 16},
                                                       }))
                                           ->mount(std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get())
                                                       ->style({
                                                           {"color", (int)0xffffffff},
                                                           {"text", renderer->driver()},
                                                           {"textHeight", 14},
                                                       }))
                                           ->mount(std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get())
                                                       ->style({
                                                           {"color", (int)0xffffffff},
                                                           {"text", vm::os::fetchCpuName()},
                                                           {"textHeight", 14},
                                                       }))
                                           ->mount(std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get())
                                                       ->style({
                                                           {"color", (int)0xffffffff},
                                                           {"text", vm::os::fetchSystemName() + " " +
                                                                        vm::os::fetchSystemVersion()},
                                                           {"textHeight", 14},
                                                       }))
                                           ->mount(std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get())
                                                       ->style({
                                                           {"color", (int)0xffffffff},
                                                           {"text", fromBytes(vm::os::fetchMemoryTotal()) + " / Page " +
                                                                        fromBytes(vm::os::fetchPageSize())},
                                                           {"textHeight", 14},
                                                       })))
                               ->mount(std::make_shared<node::OMDemiurgeRectNode>()
                                           ->style({
                                               {"color", (int)0x2c2c3433},
                                               {"flexDirection", Column},
                                               {"flexGap", 5_px},
                                               {"width", OMDemiurgeSize::fit()},
                                               {"height", OMDemiurgeSize::fit()},
                                               {"radius", glm::vec4(5.0f)},
                                               {"margin", std::array<OMDemiurgeSize, 4>{10_px, 10_px, 10_px, 10_px}},
                                               {"border", OMDemiurgeEdgeInsets{10, 10, 10, 10}},
                                               {"alignItems", OMDemiurgeAlign::FlexEnd},
                                           })
                                           ->mount(std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get())
                                                       ->style({
                                                           {"color", (int)0x00d4ffff},
                                                           {"text", "Precision stats"},
                                                           {"textHeight", 16},
                                                       }))
                                           ->mount(std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get())
                                                       ->style({
                                                           {"color", (int)0xffffffff},
                                                           {"text", ""},
                                                           {"textHeight", 14},
                                                       })
                                                       ->store(precisionNode))
                                           ->mount(std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get())
                                                       ->style({
                                                           {"color", (int)0xffffffff},
                                                           {"text", ""},
                                                           {"textHeight", 14},
                                                       })
                                                       ->store(precisionNode2)))
                               ->mount(std::make_shared<node::OMDemiurgeRectNode>()
                                           ->style({
                                               {"color", (int)0x2c2c3433},
                                               {"flexDirection", Column},
                                               {"flexGap", 5_px},
                                               {"width", OMDemiurgeSize::fit()},
                                               {"height", OMDemiurgeSize::fit()},
                                               {"radius", glm::vec4(5.0f)},
                                               {"margin", std::array<OMDemiurgeSize, 4>{10_px, 10_px, 10_px, 10_px}},
                                               {"border", OMDemiurgeEdgeInsets{10, 10, 10, 10}},
                                               {"alignItems", OMDemiurgeAlign::FlexEnd},
                                           })
                                           ->mount(std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get())
                                                       ->style({
                                                           {"color", (int)0x00d4ffff},
                                                           {"text", "Chunk stats"},
                                                           {"textHeight", 16},
                                                       }))
                                           ->store(chunkStatsPanel)
                                           ->mount(std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get())
                                                       ->style({
                                                           {"color", (int)0xffffffff},
                                                           {"text", ""},
                                                           {"textHeight", 14},
                                                       })
                                                       ->store(vState))
                                           ->mount(std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get())
                                                       ->style({
                                                           {"color", (int)0xffffffff},
                                                           {"text", ""},
                                                           {"textHeight", 14},
                                                       })
                                                       ->store(vcState))
                                           ->mount(std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get())
                                                       ->style({
                                                           {"color", (int)0xffffffff},
                                                           {"text", ""},
                                                           {"textHeight", 14},
                                                       })
                                                       ->store(vfState))
                                           ->mount(std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get())
                                                       ->style({
                                                           {"color", (int)0xffffffff},
                                                           {"text", ""},
                                                           {"textHeight", 14},
                                                       })
                                                       ->store(vtState))
                                           ->mount(std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get())
                                                       ->style({
                                                           {"color", (int)0xffffffff},
                                                           {"text", ""},
                                                           {"textHeight", 14},
                                                       })
                                                       ->store(vtcState))
                                           ->mount(std::make_shared<node::controls::OMDemiurgeLabel>(fontset.get())
                                                       ->style({
                                                           {"color", (int)0xffffffff},
                                                           {"text", ""},
                                                           {"textHeight", 14},
                                                       })
                                                       ->store(vtfState)))));

    if (operationsPanel)
    {
        operationsPanel->mountDirect(tickerDump);
    }

    if (chunkStatsPanel)
    {
        chunkStatsPanel->mountDirect(chunkInfoNode);
        chunkStatsPanel->mountDirect(compilerQueueNode);
        std::array<std::shared_ptr<demiurge::OMDemiurgeNode>, 6> faceNodes = {vState,  vcState,  vfState,
                                                                              vtState, vtcState, vtfState};
        for (size_t i = 0; i < faceNodes.size(); ++i)
        {
            auto row = std::make_shared<node::OMDemiurgePane>();
            row->style({{"flexDirection", Row},
                        {"alignItems", OMDemiurgeAlign::Center},
                        {"flexGap", OMDemiurgeSize::pixels(6.0f)}});

            chunkStatsPanel->umount(faceNodes[i]);
            row->mountDirect(faceNodes[i]);
            row->mountDirect(layerPercentNodes[i]);
            chunkStatsPanel->mountDirect(row);
        }
    }

    internal = std::make_shared<OMDemiurgeRendererHandler>(renderer, node);
    internal->tag = "debug_hud";
    internal->name = "debughud";
    renderer->registerHandler(internal);
}

OMDebugRenderer::~OMDebugRenderer()
{
    internal = nullptr;
}

void OMDebugRenderer::submitTasks()
{
}
void OMDebugRenderer::beforeFrame(openminecraft::util::OMTicker &ticker)
{
}

void OMDebugRenderer::afterFrame(openminecraft::util::OMTicker &ticker)
{
    float frameTime = 0.0f;
    {
        util::OMTickerScope s(ticker, "debug.afterFrame.sampleFrameTime");
        frameTime = renderer->fetchFrameTime();
        if (frameTime > 0.0f)
        {
            frameTimes.push_back(frameTime);

            if (frameTimes.size() > 100)
            {
                frameTimes.erase(frameTimes.begin(),
                                 frameTimes.begin() + static_cast<std::ptrdiff_t>(frameTimes.size() - 100));
            }
        }
    }

    // Throttle HUD text/layout updates to 10 Hz instead of every frame.
    static auto lastHudUpdate = std::chrono::steady_clock::now();
    const auto now = std::chrono::steady_clock::now();
    if (std::chrono::duration_cast<std::chrono::milliseconds>(now - lastHudUpdate).count() < 100)
    {
        return;
    }
    lastHudUpdate = now;

    if (!frameTimes.empty())
    {
        util::OMTickerScope s(ticker, "debug.afterFrame.fpsStats");
        double sum = 0.0;

        for (auto v : frameTimes)
        {
            sum += v;
        }

        const double avgMs = sum / static_cast<double>(frameTimes.size());
        const double avgFps = avgMs > 0.0 ? 1000.0 / avgMs : 0.0;

        std::vector<float> sorted = frameTimes;
        std::sort(sorted.begin(), sorted.end());

        auto percentile = [&](double p) -> double {
            const size_t idx =
                std::min(sorted.size() - 1, static_cast<size_t>(p * static_cast<double>(sorted.size() - 1)));
            return 1000.0 / sorted[idx];
        };

        const size_t lowCount = std::max<size_t>(1, sorted.size() / 100);
        double lowSum = 0.0;

        for (size_t i = sorted.size() - lowCount; i < sorted.size(); ++i)
        {
            lowSum += sorted[i];
        }

        const double lowMs = lowSum / static_cast<double>(lowCount);
        const double lowFps = lowMs > 0.0 ? 1000.0 / lowMs : 0.0;
        const double instantFps = 1000.0 / frameTime;

        fpsTextNode->style("text", fmt::format("FPS: {:.0f} (avg {:.0f}, p50 {:.2f} p95 {:.2f} p99 {:.2f})", instantFps,
                                               avgFps, percentile(0.50), percentile(0.95), percentile(0.99)));
    }

    util::OMTickerScope poseScope(ticker, "debug.afterFrame.pose");

    {
        util::OMTickerScope s(ticker, "debug.afterFrame.pose.camera");
        auto m = camera->getPosRaw();
        posTextNode->style("text", fmt::format("{} {} {} + {:.2f} {:.2f} {:.2f}", m.chunkx, m.chunky, m.chunkz,
                                               m.localx, m.localy, m.localz));
        povTextNode->style("text", fmt::format("Yaw {:.2f} Pitch {:.2f}", camera->getYaw(), camera->getPitch()));
    }

    {
        util::OMTickerScope s(ticker, "debug.afterFrame.pose.precision");
        auto m = camera->getPosRaw();
        float fx = std::abs(static_cast<float>(m.chunkx) * 16 + m.localx);
        double dx = std::abs(static_cast<double>(m.chunkx) * 16 + m.localx);
        float fz = std::abs(static_cast<float>(m.chunkz) * 16 + m.localz);
        double dz = std::abs(static_cast<double>(m.chunkz) * 16 + m.localz);
        precisionNode->style("text", fmt::format("float: {}", getUlpf(std::max(fx, fz))));
        precisionNode2->style("text", fmt::format("double: {}", getUlp(std::max(dx, dz))));
    }

    {
        util::OMTickerScope s(ticker, "debug.afterFrame.pose.tick");
        tickNode->style("text", fmt::format("Tick: {}", gameTickFetch()));
    }

    {
        util::OMTickerScope s(ticker, "debug.afterFrame.pose.chunks");
        if (chunkFetch && chunkInfoNode)
        {
            const auto chunkState = chunkFetch();
            chunkInfoNode->style("text", fmt::format("{} chunks / {} rendered", chunkState.first, chunkState.second));
        }
    }

    {
        util::OMTickerScope s(ticker, "debug.afterFrame.pose.compiler");
        if (compilerQueueFetch && compilerQueueNode)
        {
            uint64_t pending = compilerQueueFetch();
            uint32_t busy = 0;
            uint32_t total = 0;
            if (compilerWorkerFetch)
            {
                const auto stats = compilerWorkerFetch();
                busy = stats.first;
                total = stats.second;
            }
            if (compiledChunksFetch)
            {
                const uint64_t nowCount = compiledChunksFetch();
                const auto now = std::chrono::steady_clock::now();
                const auto elapsed = std::chrono::duration<double>(now - lastCompiledRateTime).count();
                if (elapsed >= 1.0)
                {
                    compiledChunksPerSecond =
                        static_cast<uint64_t>(static_cast<double>(nowCount - lastCompiledChunks) / elapsed);
                    lastCompiledChunks = nowCount;
                    lastCompiledRateTime = now;
                }
            }
            compilerQueueNode->style("text", fmt::format("Compiler queue: {} ({}/{} workers busy, {} chunks/s)",
                                                         pending, busy, total, compiledChunksPerSecond));
        }
    }

    if (overdrawFetch)
    {
        util::OMTickerScope s(ticker, "debug.afterFrame.layerStats");
        static constexpr std::array<const char *, 6> layerNames = {
            "Voxel", "VoxelComplex", "VoxelFluid", "VoxelTrans", "VoxelTransComplex", "VoxelTransFluid"};
        const auto stats = overdrawFetch();
        std::array<std::shared_ptr<demiurge::OMDemiurgeNode>, 6> nodes = {vState,  vcState,  vfState,
                                                                          vtState, vtcState, vtfState};
        for (size_t i = 0; i < nodes.size(); ++i)
        {
            if (nodes[i])
            {
                nodes[i]->style("text", fmt::format("{}: {} faces + {} extra", layerNames[i],
                                                    stats.layers[i].processedFaces, stats.layers[i].extraFaces));

                const double pct = stats.layers[i].extraRatio * 100.0;
                const int color = pct <= 0.0 ? 0xff55ff55 : (pct >= 75.0 ? 0xffff5555 : 0xffffdd55);
                layerPercentNodes[i]->style({{"text", fmt::format("({:.2f}%)", pct)}, {"color", color}});
            }
        }
    }
}
} // namespace openminecraft::shell::renderer
