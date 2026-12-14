#include "svk/canvas.h"

#include <utility>

namespace svk {

void Canvas::clear() {
    commands_.clear();
}

void Canvas::drawRect(const Rect& bounds, Color color, float cornerRadius) {
    if (!bounds.empty()) commands_.push_back(DrawRect{bounds, color, cornerRadius});
}

void Canvas::drawText(const Rect& bounds, std::string text, Color color, float textSize,
                      TextAlign align, bool bold) {
    if (!bounds.empty() && !text.empty() && textSize > 0.0F) {
        commands_.push_back(DrawText{bounds, std::move(text), color, textSize, align, bold});
    }
}

void Canvas::drawLine(Point from, Point to, Color color, float strokeWidth) {
    if (strokeWidth > 0.0F) commands_.push_back(DrawLine{from, to, color, strokeWidth});
}

void Canvas::pushClip(const Rect& bounds) {
    commands_.push_back(PushClip{bounds});
}

void Canvas::popClip() {
    commands_.push_back(PopClip{});
}

void Canvas::pushTranslation(float x, float y) {
    commands_.push_back(PushTranslation{x, y});
}

void Canvas::popTranslation() {
    commands_.push_back(PopTranslation{});
}

} // namespace svk
