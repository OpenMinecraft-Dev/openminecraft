#include "openminecraft/renderer/common/demiurge/node/container/om_demiurge_scrollpane.hpp"
#include "openminecraft/renderer/common/animation/om_animation_easing.hpp"
#include "openminecraft/renderer/common/demiurge/om_demiurge_geometry.hpp"
#include "openminecraft/renderer/common/demiurge/node/om_demiurge_rect.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <mutex>
#include <optional>

using namespace openminecraft::renderer::common::animation;

namespace
{
std::mutex overlayWheelMutex;
const openminecraft::renderer::common::demiurge::node::container::OMDemiurgeScrollPane *overlayWheelOwner = nullptr;
std::optional<openminecraft::renderer::common::demiurge::OMDemiurgeRect> overlayWheelRect;

// Returns true when an overlay popup claimed the wheel region under the cursor
// and the event should not be handled by this pane.
auto wheelRegionBlocks(const openminecraft::renderer::common::demiurge::node::container::OMDemiurgeScrollPane *pane,
                       float x, float y) -> bool
{
    std::lock_guard<std::mutex> lock(overlayWheelMutex);

    if (!overlayWheelRect.has_value() || overlayWheelOwner == pane)
    {
        return false;
    }

    const auto &r = *overlayWheelRect;
    return x >= r.x && x <= r.x + r.width && y >= r.y && y <= r.y + r.height;
}
} // namespace

namespace openminecraft::renderer::common::demiurge::node::container
{
OMDemiurgeScrollPane::OMDemiurgeScrollPane() : disabledAmount(0.0f)
{
    stylesStorage.put("width", OMDemiurgeSize::fill());
    stylesStorage.put("height", OMDemiurgeSize::fill());
    stylesStorage.put("wheelStep", 40.0f);
    stylesStorage.put("dragThreshold", 4.0f);
    stylesStorage.put("rubberBand", 0.45f);
    stylesStorage.put("bounceSpeed", 0.3f);
    stylesStorage.put("wheelSpeed", 0.18f);
    stylesStorage.put("inertiaFactor", 0.18f);
    stylesStorage.put("inertiaSpeed", 0.55f);
    stylesStorage.put("scrollbarThickness", 4.0f);
    stylesStorage.put("scrollbarGap", 4.0f);
    stylesStorage.put("animationSpeed", 0.18f);

    viewportClip = std::make_shared<OMDemiurgeRectNode>();
    viewportClip->style({{"position", OMDemiurgePosition::Absolute},
                         {"offsetX", OMDemiurgeSize::pixels(0.0f)},
                         {"offsetY", OMDemiurgeSize::pixels(0.0f)},
                         {"width", OMDemiurgeSize::fill()},
                         {"height", OMDemiurgeSize::fill()},
                         {"color", (int)0}});
    this->mountDirect(viewportClip);

    contentHost = std::make_shared<OMDemiurgePane>();
    contentHost->style({{"position", OMDemiurgePosition::Absolute},
                        {"offsetX", OMDemiurgeSize::pixels(0.0f)},
                        {"offsetY", OMDemiurgeSize::pixels(0.0f)},
                        {"width", OMDemiurgeSize::fit()},
                        {"height", OMDemiurgeSize::fit()}});
    this->mountDirect(contentHost);

    verticalBar = std::make_shared<OMDemiurgeScrollBar>();
    verticalBar->style({{"position", OMDemiurgePosition::Absolute},
                        {"width", OMDemiurgeSize::pixels(4.0f)},
                        {"height", OMDemiurgeSize::fill()}});
    verticalBar->setAllowOverscroll(false);
    verticalBar->setVisible(false);
    verticalBar->setOnScroll([this](float value) {
        scrollY.setTo(value);
        notifyScroll();
    });
    this->mountDirect(verticalBar);

    horizontalBar = std::make_shared<OMDemiurgeScrollBar>();
    horizontalBar->setOrientation(OMDemiurgeScrollBarOrientation::Horizontal);
    horizontalBar->style({{"position", OMDemiurgePosition::Absolute},
                          {"width", OMDemiurgeSize::fill()},
                          {"height", OMDemiurgeSize::pixels(4.0f)}});
    horizontalBar->setAllowOverscroll(false);
    horizontalBar->setVisible(false);
    horizontalBar->setOnScroll([this](float value) {
        scrollX.setTo(value);
        notifyScroll();
    });
    this->mountDirect(horizontalBar);
}

OMDemiurgeScrollPane::~OMDemiurgeScrollPane() = default;

// Applies the rubber-band resistance for a raw offset that may exceed [0, max].
auto OMDemiurgeScrollPane::rubberBand(float raw, float maxValue) -> float
{
    const float band = std::clamp(stylesStorage.get<float>("rubberBand", 0.45f), 0.02f, 1.0f);

    if (raw < 0.0f)
    {
        return raw * band;
    }

    if (raw > maxValue)
    {
        return maxValue + (raw - maxValue) * band;
    }

    return raw;
}

// Springs the offset back inside the valid range after an overscroll.
void OMDemiurgeScrollPane::applyBounce()
{
    const float speed = std::max(0.01f, stylesStorage.get<float>("bounceSpeed", 0.3f));
    const float targetX = std::clamp(scrollX.get(), 0.0f, maxScrollX);
    const float targetY = std::clamp(scrollY.get(), 0.0f, maxScrollY);

    if (std::abs(targetX - scrollX.get()) > 0.01f)
    {
        scrollX.animateTo(targetX, easeOutCubic<float>, speed);
    }
    else
    {
        scrollX.setTo(targetX);
    }

    if (std::abs(targetY - scrollY.get()) > 0.01f)
    {
        scrollY.animateTo(targetY, easeOutCubic<float>, speed);
    }
    else
    {
        scrollY.setTo(targetY);
    }
}

// Continues the scroll using the drag velocity captured on release.
void OMDemiurgeScrollPane::applyInertia()
{
    const auto now = std::chrono::steady_clock::now();
    const float idle = std::chrono::duration<float>(now - lastDragTime).count();

    if (idle > 0.1f)
    {
        dragVelocityX = 0.0f;
        dragVelocityY = 0.0f;
    }

    const float factor = std::max(0.0f, stylesStorage.get<float>("inertiaFactor", 0.18f));
    const float speed = std::max(0.05f, stylesStorage.get<float>("inertiaSpeed", 0.55f));
    const float minSpeed = 40.0f;

    const bool inertX = std::abs(dragVelocityX) > minSpeed && maxScrollX > 0.0f;
    const bool inertY = std::abs(dragVelocityY) > minSpeed && maxScrollY > 0.0f;

    if (inertX)
    {
        const float target = std::clamp(scrollX.get() + dragVelocityX * factor, 0.0f, maxScrollX);
        if (std::abs(target - scrollX.get()) > 0.5f)
        {
            scrollX.animateTo(target, easeOutCubic<float>, speed);
        }
    }

    if (inertY)
    {
        const float target = std::clamp(scrollY.get() + dragVelocityY * factor, 0.0f, maxScrollY);
        if (std::abs(target - scrollY.get()) > 0.5f)
        {
            scrollY.animateTo(target, easeOutCubic<float>, speed);
        }
    }
}

void OMDemiurgeScrollPane::notifyScroll()
{
    if (handleScroll)
    {
        handleScroll(scrollX.get(), scrollY.get());
    }
}

void OMDemiurgeScrollPane::setOrientation(OMDemiurgeScrollPaneOrientation value)
{
    orientation = value;
}

void OMDemiurgeScrollPane::setContentNode(const std::shared_ptr<OMDemiurgeNode> &content)
{
    if (contentNode == content)
    {
        return;
    }

    if (contentNode)
    {
        contentHost->umount(contentNode);
    }

    contentNode = content;

    if (contentNode)
    {
        contentHost->mountDirect(contentNode);
    }

    preserveScrollOnContentChange();
}

void OMDemiurgeScrollPane::preserveScrollOnContentChange()
{
    pressed = false;
    dragging = false;
    releaseMouse();

    // Keep the current offset as much as possible. The next update() compares
    // it against the new content metrics and clamps it to the new max.
    lastMaxScrollX = -1.0f;
    lastMaxScrollY = -1.0f;
}

void OMDemiurgeScrollPane::setContentStretch(bool value)
{
    contentStretch = value;
}

void OMDemiurgeScrollPane::setScrollOffset(float x, float y, bool notify)
{
    scrollX.setTo(x);
    scrollY.setTo(y);

    if (notify)
    {
        notifyScroll();
    }
}

auto OMDemiurgeScrollPane::getScrollX() -> float
{
    return scrollX.get();
}

auto OMDemiurgeScrollPane::getScrollY() -> float
{
    return scrollY.get();
}

void OMDemiurgeScrollPane::scrollTo(float x, float y, bool smooth, bool notify)
{
    const float tx = std::clamp(x, 0.0f, maxScrollX);
    const float ty = std::clamp(y, 0.0f, maxScrollY);

    // Drop any leftover inertia/bounce so it cannot override the animation.
    dragVelocityX = 0.0f;
    dragVelocityY = 0.0f;

    const float speed = std::max(0.01f, stylesStorage.get<float>("wheelSpeed", 0.18f));

    if (smooth)
    {
        if (maxScrollX > 0.0f && std::abs(tx - scrollX.get()) > 0.5f)
            scrollX.animateTo(tx, easeOutCubic<float>, speed);
        else
            scrollX.setTo(tx);

        if (maxScrollY > 0.0f && std::abs(ty - scrollY.get()) > 0.5f)
            scrollY.animateTo(ty, easeOutCubic<float>, speed);
        else
            scrollY.setTo(ty);
    }
    else
    {
        scrollX.setTo(tx);
        scrollY.setTo(ty);
    }

    if (notify)
    {
        notifyScroll();
    }
}

void OMDemiurgeScrollPane::scrollToBottom(bool smooth, bool notify)
{
    // Push the vertical offset to the bottom; the horizontal offset is kept.
    scrollTo(scrollX.get(), maxScrollY, smooth, notify);
}

void OMDemiurgeScrollPane::setStickToBottom(bool value)
{
    stickToBottom = value;
    if (value)
    {
        // Pin to the current bottom immediately.
        scrollToBottom(true, true);
    }
}

void OMDemiurgeScrollPane::setOnScroll(std::function<void(float, float)> handler)
{
    handleScroll = std::move(handler);
}

void OMDemiurgeScrollPane::scrollRectIntoView(const OMDemiurgeRect &rect, bool center)
{
    OMDemiurgeRect viewport{};

    try
    {
        viewport = fetchLayoutBound();
    }
    catch (const std::bad_any_cast &)
    {
        return;
    }

    const bool vertical = orientation != OMDemiurgeScrollPaneOrientation::Horizontal;
    const bool horizontal = orientation != OMDemiurgeScrollPaneOrientation::Vertical;

    if (vertical && viewHeight > 0.0f && maxScrollY > 0.0f)
    {
        const bool visible = rect.y >= viewport.y && rect.y + rect.height <= viewport.y + viewHeight;

        if (!visible)
        {
            const float centerOffset = rect.y + rect.height * 0.5f - (viewport.y + viewHeight * 0.5f);
            const float visibleOffset = rect.y - viewport.y;
            const float target = center ? scrollY.get() + centerOffset : scrollY.get() + visibleOffset;
            scrollY.setTo(std::clamp(target, 0.0f, maxScrollY));
        }
    }

    if (horizontal && viewWidth > 0.0f && maxScrollX > 0.0f)
    {
        const bool visible = rect.x >= viewport.x && rect.x + rect.width <= viewport.x + viewWidth;

        if (!visible)
        {
            const float centerOffset = rect.x + rect.width * 0.5f - (viewport.x + viewWidth * 0.5f);
            const float visibleOffset = rect.x - viewport.x;
            const float target = center ? scrollX.get() + centerOffset : scrollX.get() + visibleOffset;
            scrollX.setTo(std::clamp(target, 0.0f, maxScrollX));
        }
    }

    notifyScroll();
}

void OMDemiurgeScrollPane::setOverlayWheelRegion(const OMDemiurgeScrollPane *owner, const OMDemiurgeRect &rect)
{
    std::lock_guard<std::mutex> lock(overlayWheelMutex);
    overlayWheelOwner = owner;
    overlayWheelRect = rect;
}

void OMDemiurgeScrollPane::clearOverlayWheelRegion(const OMDemiurgeScrollPane *owner)
{
    std::lock_guard<std::mutex> lock(overlayWheelMutex);

    if (overlayWheelOwner == owner)
    {
        overlayWheelOwner = nullptr;
        overlayWheelRect.reset();
    }
}

void OMDemiurgeScrollPane::update()
{
    const bool vertical = orientation != OMDemiurgeScrollPaneOrientation::Horizontal;
    const bool horizontal = orientation != OMDemiurgeScrollPaneOrientation::Vertical;

    float width = 0.0f;
    float height = 0.0f;

    try
    {
        auto bound = fetchLayoutBound();
        width = std::max(0.0f, bound.width);
        height = std::max(0.0f, bound.height);
    }
    catch (std::bad_any_cast &)
    {
    }

    const float thickness = std::max(2.0f, stylesStorage.get<float>("scrollbarThickness", 4.0f));
    const float gap = std::max(0.0f, stylesStorage.get<float>("scrollbarGap", 4.0f));
    const float paneWidth = width;
    const float paneHeight = height;
    const bool paneChanged = paneWidth != lastPaneWidth || paneHeight != lastPaneHeight;
    lastPaneWidth = paneWidth;
    lastPaneHeight = paneHeight;

    // Resize can happen several times per second. Re-layout with the new
    // cross-axis constraint before reading the measured content size.
    if (paneChanged)
    {
        if (orientation == OMDemiurgeScrollPaneOrientation::Vertical)
        {
            const float provisionalWidth = std::max(0.0f, paneWidth - thickness - gap);
            contentHost->style("width", OMDemiurgeSize::pixels(provisionalWidth));
            contentHost->layout(provisionalWidth, YGUndefined);
        }
        else if (orientation == OMDemiurgeScrollPaneOrientation::Horizontal)
        {
            const float provisionalHeight = std::max(0.0f, paneHeight - thickness - gap);
            contentHost->style("height", OMDemiurgeSize::pixels(provisionalHeight));
            contentHost->layout(YGUndefined, provisionalHeight);
        }
    }

    contentWidth = 0.0f;
    contentHeight = 0.0f;

    try
    {
        auto bound = contentHost->fetchLayoutBound();
        contentWidth = std::max(0.0f, bound.width);
        contentHeight = std::max(0.0f, bound.height);
    }
    catch (std::bad_any_cast &)
    {
    }

    // Reserve space for the scroll bars so they never overlap the content.
    bool verticalVisible = false;
    bool horizontalVisible = false;

    if (orientation == OMDemiurgeScrollPaneOrientation::Both)
    {
        for (int pass = 0; pass < 3; ++pass)
        {
            const float candidateW = std::max(0.0f, paneWidth - (verticalVisible ? thickness + gap : 0.0f));
            const float candidateH = std::max(0.0f, paneHeight - (horizontalVisible ? thickness + gap : 0.0f));
            verticalVisible = contentHeight > candidateH + 0.5f;
            horizontalVisible = contentWidth > candidateW + 0.5f;
        }
    }
    else
    {
        verticalVisible = vertical && contentHeight > paneHeight + 0.5f;
        horizontalVisible = horizontal && contentWidth > paneWidth + 0.5f;
    }

    viewWidth = std::max(0.0f, paneWidth - (verticalVisible ? thickness + gap : 0.0f));
    viewHeight = std::max(0.0f, paneHeight - (horizontalVisible ? thickness + gap : 0.0f));

    // Content layout: the scroll axis is free, the cross axis is constrained to
    // the viewport when stretch is enabled (the viewport excludes scroll bars).
    if (orientation == OMDemiurgeScrollPaneOrientation::Vertical)
    {
        contentHost->style("width", contentStretch ? OMDemiurgeSize::pixels(viewWidth) : OMDemiurgeSize::fit())
            ->style("height", OMDemiurgeSize::fit());
    }
    else if (orientation == OMDemiurgeScrollPaneOrientation::Horizontal)
    {
        contentHost->style("width", OMDemiurgeSize::fit())
            ->style("height", contentStretch ? OMDemiurgeSize::pixels(viewHeight) : OMDemiurgeSize::fit());
    }
    else
    {
        contentHost->style("width", OMDemiurgeSize::fit())->style("height", OMDemiurgeSize::fit());
    }

    if (paneChanged)
    {
        if (orientation == OMDemiurgeScrollPaneOrientation::Vertical)
        {
            contentHost->layout(viewWidth, YGUndefined);
        }
        else if (orientation == OMDemiurgeScrollPaneOrientation::Horizontal)
        {
            contentHost->layout(YGUndefined, viewHeight);
        }

        try
        {
            const auto bound = contentHost->fetchLayoutBound();
            contentWidth = std::max(0.0f, bound.width);
            contentHeight = std::max(0.0f, bound.height);
        }
        catch (std::bad_any_cast &)
        {
        }
    }

    maxScrollX = std::max(0.0f, contentWidth - viewWidth);
    maxScrollY = std::max(0.0f, contentHeight - viewHeight);

    // Sticky bottom: while enabled, follow the bottom as the content grows.
    // This runs before the visibility clamp below so a shrinking case still
    // benefits from the clamp. A smooth animation would lag behind a fast
    // stream of appended lines, so we pin instantly.
    if (stickToBottom && !dragging && !pressed && maxScrollY > 0.0f)
    {
        if (maxScrollY > lastMaxScrollY + 0.5f)
        {
            scrollY.setTo(maxScrollY);
        }
    }

    // If the content fits, the bar must disappear even if the previous layout
    // still reserved space for it during this frame.
    if (maxScrollY <= 0.5f)
    {
        verticalVisible = false;
    }
    if (maxScrollX <= 0.5f)
    {
        horizontalVisible = false;
    }

    // Only react to a meaningful shrink. The content viewport can jitter by a
    // pixel while scrollbars are laid out, and clamping on every jitter would
    // cancel wheel/bounce/inertia animations.
    const bool contentShrunk = maxScrollX + 1.5f < lastMaxScrollX || maxScrollY + 1.5f < lastMaxScrollY;

    lastMaxScrollX = maxScrollX;
    lastMaxScrollY = maxScrollY;

    if (contentShrunk && !dragging && !pressed)
    {
        const float currentX = scrollX.get();
        const float currentY = scrollY.get();

        if (currentX < 0.0f || currentX > maxScrollX)
        {
            scrollX.setTo(std::clamp(currentX, 0.0f, maxScrollX));
        }

        if (currentY < 0.0f || currentY > maxScrollY)
        {
            scrollY.setTo(std::clamp(currentY, 0.0f, maxScrollY));
        }
    }

    float visualX = rubberBand(scrollX.get(), maxScrollX);
    float visualY = rubberBand(scrollY.get(), maxScrollY);

    if (std::abs(visualX) < 0.05f)
    {
        visualX = 0.0f;
    }
    else if (std::abs(visualX - maxScrollX) < 0.05f)
    {
        visualX = maxScrollX;
    }

    if (std::abs(visualY) < 0.05f)
    {
        visualY = 0.0f;
    }
    else if (std::abs(visualY - maxScrollY) < 0.05f)
    {
        visualY = maxScrollY;
    }

    viewportClip->style("width", OMDemiurgeSize::pixels(viewWidth))
        ->style("height", OMDemiurgeSize::pixels(viewHeight));
    contentHost->setClipNode(viewportClip);
    contentHost->style("offsetX", OMDemiurgeSize::pixels(-visualX))->style("offsetY", OMDemiurgeSize::pixels(-visualY));

    verticalBar->setVisible(verticalVisible);
    horizontalBar->setVisible(horizontalVisible);

    // A hidden bar must not keep a stale layout slot or stale channel elements
    // from the previous frame.
    if (!verticalVisible)
    {
        verticalBar->style("width", OMDemiurgeSize::pixels(0.0f))->style("height", OMDemiurgeSize::pixels(0.0f));
        if (!verticalReleased)
        {
            verticalBar->remove();
            verticalReleased = true;
        }
    }
    else
    {
        verticalReleased = false;
    }

    if (!horizontalVisible)
    {
        horizontalBar->style("width", OMDemiurgeSize::pixels(0.0f))->style("height", OMDemiurgeSize::pixels(0.0f));
        if (!horizontalReleased)
        {
            horizontalBar->remove();
            horizontalReleased = true;
        }
    }
    else
    {
        horizontalReleased = false;
    }

    if (verticalVisible)
    {
        verticalBar->style("width", OMDemiurgeSize::pixels(thickness))
            ->style("height", OMDemiurgeSize::pixels(std::max(1.0f, viewHeight)))
            ->style("offsetX", OMDemiurgeSize::pixels(std::max(0.0f, paneWidth - thickness)))
            ->style("offsetY", OMDemiurgeSize::pixels(0.0f));
        verticalBar->setMetrics(viewHeight, contentHeight);
        verticalBar->setScrollOffset(visualY, false);

        const float rawY = scrollY.get();
        verticalBar->setVisualOverscroll(rawY < 0.0f ? -rawY : std::max(0.0f, rawY - maxScrollY));
    }

    if (horizontalVisible)
    {
        horizontalBar->style("width", OMDemiurgeSize::pixels(std::max(1.0f, viewWidth)))
            ->style("height", OMDemiurgeSize::pixels(thickness))
            ->style("offsetX", OMDemiurgeSize::pixels(0.0f))
            ->style("offsetY", OMDemiurgeSize::pixels(std::max(0.0f, paneHeight - thickness)));
        horizontalBar->setMetrics(viewWidth, contentWidth);
        horizontalBar->setScrollOffset(visualX, false);

        const float rawX = scrollX.get();
        horizontalBar->setVisualOverscroll(rawX < 0.0f ? -rawX : std::max(0.0f, rawX - maxScrollX));
    }

    verticalBar->setDisabled(disabled, false);
    horizontalBar->setDisabled(disabled, false);

    OMDemiurgePane::update();
}

auto OMDemiurgeScrollPane::processMouseDown(float x, float y, uint8_t button) -> OMDemiurgeEventResult
{
    if (disabled || button != 1)
    {
        return Ignored;
    }

    pressed = true;
    dragging = false;
    pressX = x;
    pressY = y;
    dragStartX = scrollX.get();
    dragStartY = scrollY.get();
    dragVelocityX = 0.0f;
    dragVelocityY = 0.0f;
    lastDragTime = std::chrono::steady_clock::now();
    captureMouse();
    return Ignored;
}

auto OMDemiurgeScrollPane::updateDrag(float x, float y) -> OMDemiurgeEventResult
{
    const bool vertical = orientation != OMDemiurgeScrollPaneOrientation::Horizontal;
    const bool horizontal = orientation != OMDemiurgeScrollPaneOrientation::Vertical;
    const float threshold = std::max(1.0f, stylesStorage.get<float>("dragThreshold", 4.0f));
    const float dx = x - pressX;
    const float dy = y - pressY;

    if (!dragging)
    {
        if ((horizontal && std::abs(dx) > threshold) || (vertical && std::abs(dy) > threshold))
        {
            dragging = true;
        }
        else
        {
            return Ignored;
        }
    }

    const float oldX = scrollX.get();
    const float oldY = scrollY.get();
    float nextX = oldX;
    float nextY = oldY;

    if (horizontal && maxScrollX > 0.0f)
    {
        nextX = dragStartX - dx;
    }

    if (vertical && maxScrollY > 0.0f)
    {
        nextY = dragStartY - dy;
    }

    const auto now = std::chrono::steady_clock::now();
    const float dt = std::chrono::duration<float>(now - lastDragTime).count();

    if (dt > 0.001f)
    {
        dragVelocityX = std::clamp((nextX - oldX) / dt, -6000.0f, 6000.0f);
        dragVelocityY = std::clamp((nextY - oldY) / dt, -6000.0f, 6000.0f);
        lastDragTime = now;
    }

    scrollX.setTo(nextX);
    scrollY.setTo(nextY);

    notifyScroll();
    return Handled;
}

auto OMDemiurgeScrollPane::processMouseMove(float x, float y) -> OMDemiurgeEventResult
{
    if (!pressed || disabled)
    {
        return Ignored;
    }

    // A child (button/slider/...) may have taken the capture; in that case the
    // press does not belong to the pane anymore (used to cancel stale presses).
    if (!hasMouseCapture())
    {
        pressed = false;
        return Ignored;
    }

    return updateDrag(x, y);
}

auto OMDemiurgeScrollPane::processNestedDrag(const std::shared_ptr<OMDemiurgeNode> &captured,
                                             const OMDemiurgeEvent &event) -> OMDemiurgeEventResult
{
    if (disabled || event.type != OMDemiurgeEventType::MouseMove || !pressed)
    {
        return Ignored;
    }

    // A focused control (slider, switch, input, ...) is being manipulated: its
    // drag must not turn into a pane scroll.
    if (captured && captured->hasFocus())
    {
        return Ignored;
    }

    // A ScrollBar drag (including this pane's own bars or a bar embedded in the
    // content) owns the mouse capture; do not steal it.
    if (captured && dynamic_cast<OMDemiurgeScrollBar *>(captured.get()) != nullptr)
    {
        return Ignored;
    }

    const auto result = updateDrag(event.x, event.y);

    if (result == Handled && !hasMouseCapture())
    {
        // The press started on a child that captured the mouse; take the
        // capture over as soon as the drag threshold is crossed.
        captureMouse();
    }

    return result;
}

auto OMDemiurgeScrollPane::processMouseUp(float x, float y, uint8_t button) -> OMDemiurgeEventResult
{
    if (!pressed || button != 1)
    {
        return Ignored;
    }

    const bool wasDragging = dragging;
    pressed = false;
    dragging = false;
    releaseMouse();

    if (wasDragging)
    {
        const bool outside =
            scrollX.get() < 0.0f || scrollX.get() > maxScrollX || scrollY.get() < 0.0f || scrollY.get() > maxScrollY;

        if (outside)
        {
            applyBounce();
        }
        else
        {
            applyInertia();
        }

        notifyScroll();
        return Handled;
    }

    return Ignored;
}

auto OMDemiurgeScrollPane::processMouseScroll(float x, float y, float wx, float wy) -> OMDemiurgeEventResult
{
    if (disabled || !containsPoint(x, y) || wheelRegionBlocks(this, x, y))
    {
        return Ignored;
    }

    const bool vertical = orientation != OMDemiurgeScrollPaneOrientation::Horizontal;
    const bool horizontal = orientation != OMDemiurgeScrollPaneOrientation::Vertical;
    const float step = std::max(1.0f, stylesStorage.get<float>("wheelStep", 40.0f));
    const float speed = std::max(0.01f, stylesStorage.get<float>("wheelSpeed", 0.18f));
    bool consumed = false;

    // Scrolling up while stick-to-bottom is on means the user wants to read
    // history, so release the sticky anchor.
    if (stickToBottom && wy < 0.0f)
    {
        stickToBottom = false;
    }

    if (vertical && maxScrollY > 0.0f && wy != 0.0f)
    {
        const float current = scrollY.get();
        const float target = std::clamp(current - wy * step, 0.0f, maxScrollY);
        const bool atEdge = target <= 0.01f || target >= maxScrollY - 0.01f;

        if (std::abs(target - current) < 0.5f || (atEdge && std::abs(target - current) < 2.0f))
        {
            scrollY.setTo(target);
        }
        else
        {
            scrollY.animateTo(target, easeOutCubic<float>, speed);
        }

        consumed = true;
    }

    if (horizontal && maxScrollX > 0.0f && wx != 0.0f)
    {
        const float current = scrollX.get();
        const float target = std::clamp(current - wx * step, 0.0f, maxScrollX);
        const bool atEdge = target <= 0.01f || target >= maxScrollX - 0.01f;

        if (std::abs(target - current) < 0.5f || (atEdge && std::abs(target - current) < 2.0f))
        {
            scrollX.setTo(target);
        }
        else
        {
            scrollX.animateTo(target, easeOutCubic<float>, speed);
        }

        consumed = true;
    }

    if (consumed)
    {
        notifyScroll();
        return Handled;
    }

    return Ignored;
}

void OMDemiurgeScrollPane::setDisabled(bool value, bool animate)
{
    if (disabled == value)
    {
        return;
    }

    disabled = value;

    if (animate)
    {
        disabledAmount.animateTo(value ? 1.0f : 0.0f, easeOutCirc<float>,
                                 stylesStorage.get<float>("animationSpeed", 0.18f));
    }
    else
    {
        disabledAmount.setTo(value ? 1.0f : 0.0f);
    }
}
} // namespace openminecraft::renderer::common::demiurge::node::container