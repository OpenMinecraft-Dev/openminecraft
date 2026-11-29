#ifndef OM_RENDERER_HANDLER_HPP
#define OM_RENDERER_HANDLER_HPP

#include "openminecraft/renderer/om_renderer_layer.hpp"
#include "openminecraft/renderer/om_renderer_object.hpp"
#include <string>
namespace openminecraft::util
{
class OMTicker;
}

namespace openminecraft::renderer::common
{
class OMRendererHandler : public OMRendererObject
{
  public:
    OMRendererHandler(OMRenderer *renderer)
    {
    }
    virtual ~OMRendererHandler() = default;

    virtual void beforeFrame(openminecraft::util::OMTicker &ticker) = 0;
    virtual void afterFrame(openminecraft::util::OMTicker &ticker) = 0;
    virtual void submitTasks() = 0;

    // Short name used by the in-app OMTicker debugger.
    std::string tag = "handler";

    inline auto objType() -> OMRendererObjectType override
    {
        return Handler;
    }
};
} // namespace openminecraft::renderer::common

#endif
