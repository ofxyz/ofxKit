#include "View2DMouseAdapter.h"

namespace ofkitty {

void View2DMouseAdapter::attach(View2DState& view)
{
    view_ = &view;
}

void View2DMouseAdapter::mouseScrolled(ofMouseEventArgs& e)
{
    if (!view_ || !view_->hovered) return;
    view_->applyScrollZoom(e.scrollY, static_cast<float>(e.x), static_cast<float>(e.y));
}

void View2DMouseAdapter::mouseDragged(ofMouseEventArgs& e)
{
    if (!view_) return;
    const bool isPan = (panOnMiddle && e.button == OF_MOUSE_BUTTON_MIDDLE)
                    || (panOnAltLMB && e.button == OF_MOUSE_BUTTON_LEFT
                        && (ofGetKeyPressed(OF_KEY_ALT)));
    if (isPan) {
        view_->applyPanDelta(
            static_cast<float>(e.x) - prevX_,
            static_cast<float>(e.y) - prevY_);
    }
    prevX_ = static_cast<float>(e.x);
    prevY_ = static_cast<float>(e.y);
}

void View2DMouseAdapter::mousePressed(ofMouseEventArgs& e)
{
    prevX_ = static_cast<float>(e.x);
    prevY_ = static_cast<float>(e.y);
}

void View2DMouseAdapter::mouseDoubleClicked(ofMouseEventArgs& e)
{
    if (!view_ || !view_->hovered) return;
    if (e.button == OF_MOUSE_BUTTON_LEFT)
        view_->fitToCanvas();
}

} // namespace ofkitty
