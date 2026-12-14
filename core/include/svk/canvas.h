#pragma once

#include "svk/geometry.h"

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

namespace svk {

// 32 位 ARGB，与 Android Color 和鸿蒙软件后端的打包格式一致。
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

// 命令中的坐标均为当前绘制目标的物理像素坐标；命令顺序就是绘制顺序。
// 文本由平台后端按单行裁剪绘制，core 不负责整形、换行或精确字体测量。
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

struct PushTranslation {
    float x = 0.0F;
    float y = 0.0F;
};

struct PopTranslation {};

using DrawCommand = std::variant<DrawRect, DrawText, DrawLine, PushClip, PopClip, PushTranslation, PopTranslation>;

// Canvas 只记录一帧的平台无关命令；调用方在提交后读取，不在绘制阶段执行平台副作用。
// 它既不在记录时访问系统 Canvas，也不拥有渲染目标；同一实例可跨帧保留并复用上一批命令。
class Canvas {
public:
    // 清空当前命令并准备完整重绘；此前保存的元素引用和迭代器随后失效。
    void clear();
    // 空矩形、空文本或非正字号/线宽不会生成命令。
    void drawRect(const Rect& bounds, Color color, float cornerRadius = 0.0F);
    void drawText(const Rect& bounds, std::string text, Color color, float textSize,
                  TextAlign align = TextAlign::Left, bool bold = false);
    void drawLine(Point from, Point to, Color color, float strokeWidth = 1.0F);
    // 裁剪按栈工作，调用方必须在同一绘制路径中成对 push/pop。
    void pushClip(const Rect& bounds);
    void popClip();
    // 平移只影响后续绘制命令，按栈与 popTranslation 成对使用，不改写 View 布局或命中几何。
    void pushTranslation(float x, float y);
    void popTranslation();

    // 借用当前命令序列；clear() 或追加命令后需重新读取，旧元素引用和迭代器可能失效。
    const std::vector<DrawCommand>& commands() const { return commands_; }

private:
    std::vector<DrawCommand> commands_;
};

} // namespace svk
