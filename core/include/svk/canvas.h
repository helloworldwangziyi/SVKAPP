#pragma once

#include "svk/geometry.h"

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

namespace svk {

struct Color {
    uint32_t value = 0;

    static Color rgba(uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha = 255) {
        return Color{(static_cast<uint32_t>(alpha) << 24U) |
                     (static_cast<uint32_t>(red) << 16U) |
                     (static_cast<uint32_t>(green) << 8U) |
                     static_cast<uint32_t>(blue)};
    }

    uint32_t withAlpha(uint8_t alpha) const {
        return (value & 0x00FFFFFFU) | (static_cast<uint32_t>(alpha) << 24U);
    }
};

enum class TextAlign { Left, Center, Right };

struct DrawRect {
    Rect bounds;
    Color color;
    float cornerRadius = 0.0F;
};

struct DrawText {
    Rect bounds;
    std::string text;
    Color color;
    float textSize = 0.0F;
    TextAlign align = TextAlign::Left;
    bool bold = false;
};

struct DrawLine {
    Point from;
    Point to;
    Color color;
    float strokeWidth = 1.0F;
};

struct PushClip {
    Rect bounds;
};

struct PopClip {};

using DrawCommand = std::variant<DrawRect, DrawText, DrawLine, PushClip, PopClip>;

// Canvas 只记录一帧的平台无关命令；调用方在提交后读取，不在绘制阶段执行平台副作用。
class Canvas {
public:
    void clear();
    void drawRect(const Rect& bounds, Color color, float cornerRadius = 0.0F);
    void drawText(const Rect& bounds, std::string text, Color color, float textSize,
                  TextAlign align = TextAlign::Left, bool bold = false);
    void drawLine(Point from, Point to, Color color, float strokeWidth = 1.0F);
    void pushClip(const Rect& bounds);
    void popClip();

    const std::vector<DrawCommand>& commands() const { return commands_; }

private:
    std::vector<DrawCommand> commands_;
};

} // namespace svk
