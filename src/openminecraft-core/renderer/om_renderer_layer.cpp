#include <utility>

#include "openminecraft/renderer/om_renderer_layer.hpp"
#include "openminecraft/renderer/common/om_renderer_shadermanager.hpp"
#include "openminecraft/log/om_log_common.hpp"
#include <algorithm>
#include <vector>

namespace openminecraft::renderer
{
OMRenderer::OMRenderer(AppInfo info, void *window, std::string shaderPath)
    : lifeCycle(std::make_unique<common::OMRendererLifeCycle>()), shaderManager(shaderPath), window(window),
      info(std::move(info))
{
}
void OMRenderer::dumpTaskGpuTimes()
{
    collectGpuTaskTimings();

    std::vector<std::pair<std::string, float>> times;
    times.reserve(tasks.size());
    for (auto &p : tasks)
    {
        if (p.second)
        {
            times.emplace_back(p.first, p.second->gpuTimeMs());
        }
    }

    std::sort(times.begin(), times.end(), [](const auto &a, const auto &b) { return a.second > b.second; });

    log::OMLogger logger("gpu.task");
    logger.info("last-frame GPU task times ({} tasks):", times.size());
    for (auto &t : times)
    {
        logger.info("  {:<28} {:8.3f} ms", t.first, t.second);
    }
}

} // namespace openminecraft::renderer
