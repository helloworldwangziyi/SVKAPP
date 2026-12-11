#pragma once

#include "svk/view.h"

#include <memory>
#include <string>

namespace svkapp::demo {

inline std::unique_ptr<svk::TextView> makeLabel(svk::ViewId id, const std::string& text,
                                                float density, float size, float height) {
    auto view = std::make_unique<svk::TextView>(id, text, size * density);
    view->layoutParams().width = svk::Dimension::matchParent();
    view->layoutParams().height = svk::Dimension::fixed(height * density);
    return view;
}

inline std::unique_ptr<svk::Button> makeButton(svk::ViewId id, const std::string& text,
                                               float density) {
    auto view = std::make_unique<svk::Button>(id, text, 17.0F * density);
    view->layoutParams().width = svk::Dimension::matchParent();
    view->layoutParams().height = svk::Dimension::fixed(56.0F * density);
    view->setCornerRadius(12.0F * density);
    return view;
}

inline std::unique_ptr<svk::View> makeSpacer(svk::ViewId id) {
    auto view = std::make_unique<svk::View>(id);
    view->layoutParams().width = svk::Dimension::matchParent();
    view->layoutParams().weight = 1.0F;
    return view;
}

} // namespace svkapp::demo
