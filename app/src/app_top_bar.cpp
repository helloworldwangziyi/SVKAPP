#include "app_top_bar.h"

#include <algorithm>
#include <memory>
#include <utility>

namespace svkapp::demo {

AppTopBar::AppTopBar(svk::ViewId id, float density, svk::ViewId titleId, std::string title,
                     svk::ViewId backId, std::string backText, std::function<void()> onBack,
                     svk::ViewId actionId, std::string actionText, std::function<void()> onAction,
                     float separatorThickness)
    : ViewGroup(id), density_(density),
      separatorThickness_(separatorThickness > 0.0F ? separatorThickness : density) {
    layoutParams_.width = svk::Dimension::matchParent();
    layoutParams_.height = svk::Dimension::fixed(60.0F * density_);

    auto titleView = std::make_unique<svk::TextView>(titleId, std::move(title), 20.0F * density_);
    titleView->setTextAlign(svk::TextAlign::Center);
    titleView->setBold(true);
    title_ = static_cast<svk::TextView*>(&addChild(std::move(titleView)));

    auto back = std::make_unique<svk::Button>(backId, std::move(backText), 15.0F * density_);
    back->setBackground(svk::Color::rgba(78, 84, 98));
    back->setOnClick(std::move(onBack));
    back_ = static_cast<svk::Button*>(&addChild(std::move(back)));

    if (actionId != 0) {
        auto action = std::make_unique<svk::Button>(actionId, std::move(actionText), 15.0F * density_);
        action->setBackground(svk::Color::rgba(107, 75, 164));
        action->setOnClick(std::move(onAction));
        action_ = static_cast<svk::Button*>(&addChild(std::move(action)));
    }
}

void AppTopBar::layout(const svk::Rect& frame) {
    View::layout(frame);
    title_->layout(svk::Rect{
        frame_.x + 82.0F * density_, frame_.y,
        std::max(0.0F, frame_.width - 164.0F * density_), frame_.height});
    back_->layout(svk::Rect{frame_.x + 8.0F * density_, frame_.y + 6.0F * density_,
                            66.0F * density_, frame_.height - 12.0F * density_});
    if (action_ != nullptr) {
        action_->layout(svk::Rect{frame_.right() - 74.0F * density_, frame_.y + 6.0F * density_,
                                  66.0F * density_, frame_.height - 12.0F * density_});
    }
}

void AppTopBar::onDraw(svk::Canvas& canvas) const {
    canvas.drawRect(frame_, svk::Color::rgba(252, 252, 255));
    canvas.drawLine(svk::Point{frame_.x, frame_.bottom() - density_},
                    svk::Point{frame_.right(), frame_.bottom() - density_},
                    svk::Color::rgba(222, 224, 232), separatorThickness_);
}

} // namespace svkapp::demo
