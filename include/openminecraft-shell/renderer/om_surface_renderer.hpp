#ifndef OM_SURFACE_RENDERER_HPP
#define OM_SURFACE_RENDERER_HPP

#include "openminecraft/renderer/common/animation/om_animation_value.hpp"
#include "openminecraft/renderer/common/om_renderer_handler.hpp"
#include "openminecraft/renderer/common/demiurge/om_demiurge_node.hpp"
#include "openminecraft/renderer/common/om_renderer_handler.hpp"
#include "openminecraft/renderer/common/demiurge/node/controls/om_demiurge_button.hpp"
#include "openminecraft/renderer/common/demiurge/node/controls/om_demiurge_checkbox.hpp"
#include "openminecraft/renderer/common/demiurge/node/controls/om_demiurge_radiobox.hpp"
#include "openminecraft/renderer/common/demiurge/node/controls/om_demiurge_badge.hpp"
#include "openminecraft/renderer/common/demiurge/node/controls/om_demiurge_divider.hpp"
#include "openminecraft/renderer/common/demiurge/node/controls/om_demiurge_iconbutton.hpp"
#include "openminecraft/renderer/common/demiurge/node/controls/om_demiurge_textedit.hpp"
#include "openminecraft/renderer/common/demiurge/node/controls/om_demiurge_dropdown_selector.hpp"
#include "openminecraft/renderer/common/demiurge/node/container/om_demiurge_tabs.hpp"
#include "openminecraft/renderer/common/demiurge/node/controls/om_demiurge_scrollbar.hpp"
#include "openminecraft/renderer/common/demiurge/node/container/om_demiurge_scrollpane.hpp"
#include "openminecraft/renderer/common/demiurge/node/controls/om_demiurge_textinput.hpp"
#include "openminecraft/renderer/common/demiurge/node/controls/om_demiurge_link.hpp"
#include "openminecraft/renderer/common/demiurge/node/controls/om_demiurge_progressbar.hpp"
#include "openminecraft/renderer/common/demiurge/node/controls/om_demiurge_slider.hpp"
#include "openminecraft/renderer/common/demiurge/node/controls/om_demiurge_spinner.hpp"
#include "openminecraft/renderer/common/demiurge/node/controls/om_demiurge_switch.hpp"
#include "openminecraft/renderer/common/demiurge/om_demiurge_rendererhandler.hpp"
#include "openminecraft/util/om_util_ticker_debug.hpp"
#include <vector>
namespace openminecraft::renderer::common::demiurge::node::controls
{
class OMDemiurgeDialog;
}

namespace openminecraft::shell::renderer
{
class OMSurfaceRenderer : public openminecraft::renderer::common::OMRendererHandler
{
  public:
    OMSurfaceRenderer(openminecraft::renderer::OMRenderer *renderer,
                      openminecraft::renderer::common::event::OMEventBusWrap &);
    virtual ~OMSurfaceRenderer() override;

    void submitTasks() override;
    void beforeFrame(openminecraft::util::OMTicker &ticker) override;
    void afterFrame(openminecraft::util::OMTicker &ticker) override;

    std::shared_ptr<openminecraft::renderer::common::demiurge::node::controls::OMDemiurgeProgressBar> chunkStatusBar;

    openminecraft::renderer::OMRenderer *renderer;
    std::shared_ptr<openminecraft::renderer::common::demiurge::OMDemiurgeNode> node;
    std::shared_ptr<openminecraft::renderer::common::demiurge::node::controls::OMDemiurgeCheckBox> checkBox;
    std::shared_ptr<openminecraft::renderer::common::demiurge::node::controls::OMDemiurgeButton> demoButton, quitButton;
    std::shared_ptr<openminecraft::renderer::common::demiurge::node::controls::OMDemiurgeProgressBar> demoProgressBar;
    std::shared_ptr<openminecraft::renderer::common::demiurge::node::controls::OMDemiurgeButton> demoProgError,
        demoProgIndetermined, demoProgNorm;
    std::shared_ptr<openminecraft::renderer::common::demiurge::node::controls::OMDemiurgeRadioGroup> radioGroup;
    std::shared_ptr<openminecraft::renderer::common::demiurge::node::controls::OMDemiurgeRadioBox> radioA, radioB;
    std::shared_ptr<openminecraft::renderer::common::demiurge::node::controls::OMDemiurgeSwitch> demoSwitch;
    std::shared_ptr<openminecraft::renderer::common::demiurge::node::controls::OMDemiurgeSlider> demoSlider;
    std::shared_ptr<openminecraft::renderer::common::demiurge::node::controls::OMDemiurgeSpinner> demoSpinner;
    std::shared_ptr<openminecraft::renderer::common::demiurge::node::controls::OMDemiurgeIconButton> demoIconButton;
    std::shared_ptr<openminecraft::renderer::common::demiurge::node::controls::OMDemiurgeBadge> demoBadge;
    std::shared_ptr<openminecraft::renderer::common::demiurge::node::controls::OMDemiurgeLink> demoLink;
    std::shared_ptr<openminecraft::renderer::common::demiurge::node::controls::OMDemiurgeTextInput> demoInput;
    std::shared_ptr<openminecraft::renderer::common::demiurge::node::controls::OMDemiurgeTextEdit> demoTextEdit;
    std::shared_ptr<openminecraft::renderer::common::demiurge::node::controls::OMDemiurgeDropDownSelector> demoSelector;
    std::shared_ptr<openminecraft::renderer::common::demiurge::node::container::OMDemiurgeTabPane> demoTabs;
    std::shared_ptr<openminecraft::renderer::common::demiurge::node::controls::OMDemiurgeDialog> dialog;
    std::shared_ptr<openminecraft::renderer::common::demiurge::node::controls::OMDemiurgeDialog> dialog2;
    std::shared_ptr<openminecraft::renderer::common::demiurge::node::controls::OMDemiurgeButton> dialogDemoButton;
    std::shared_ptr<openminecraft::renderer::common::demiurge::node::controls::OMDemiurgeScrollBar> demoScrollBar;
    std::shared_ptr<openminecraft::renderer::common::demiurge::node::container::OMDemiurgeScrollPane> demoScrollPane;
    std::shared_ptr<openminecraft::renderer::common::demiurge::OMDemiurgeRendererHandler> internal;
    openminecraft::renderer::common::animation::OMAnimationValue<float> offset;

    std::shared_ptr<openminecraft::geom::OMFontSet> fontset;

    std::shared_ptr<openminecraft::renderer::common::demiurge::node::OMDemiurgePane> tickerPage;
    std::shared_ptr<openminecraft::renderer::common::demiurge::node::OMDemiurgePane> tickerList;
    std::shared_ptr<openminecraft::util::OMTickDebugNode> tickerRoot;
    std::vector<std::shared_ptr<openminecraft::util::OMTickDebugNode>> tickerPath;
    std::shared_ptr<openminecraft::util::OMTickDebugNode> tickerDrillRequest;
    bool tickerBackRequested = false;

    openminecraft::renderer::common::event::OMEventBusWrap &bus;
    void openScreen();

    void captureTicker();
    void rebuildTickerView();
    void requestTickerDrill(const std::shared_ptr<openminecraft::util::OMTickDebugNode> &node);
    void requestTickerBack();
};
} // namespace openminecraft::shell::renderer

#endif