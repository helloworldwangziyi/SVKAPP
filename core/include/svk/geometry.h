#pragma once

#include <algorithm>
#include <cmath>

namespace svk {

// 公共几何统一使用物理像素、左上角原点；平台负责 dp/vp 与物理像素的转换。
struct Point {
    float x = 0.0F;
    float y = 0.0F;
};

struct Size {
    float width = 0.0F;
    float height = 0.0F;
};

struct Insets {
    float left = 0.0F;
    float top = 0.0F;
    float right = 0.0F;
    float bottom = 0.0F;

    float horizontal() const { return left + right; }
    float vertical() const { return top + bottom; }
};

// 轴对齐矩形。View::frame 使用 Scene/宿主绝对坐标，右边界和下边界不包含在命中范围内。
struct Rect {
    float x = 0.0F;
    float y = 0.0F;
    float width = 0.0F;
    float height = 0.0F;

    float left() const { return x; }
    float top() const { return y; }
    float right() const { return x + width; }
    float bottom() const { return y + height; }
    float centerX() const { return x + width * 0.5F; }
    float centerY() const { return y + height * 0.5F; }
    bool empty() const { return width <= 0.0F || height <= 0.0F; }
    bool contains(Point point) const {
        return point.x >= left() && point.x < right() && point.y >= top() && point.y < bottom();
    }
};

// measure 的输入：约束向下传递，尺寸向上返回。max 可为正无穷表示该轴不限制。
struct Constraints {
    float minWidth = 0.0F;
    float maxWidth = 0.0F;
    float minHeight = 0.0F;
    float maxHeight = 0.0F;

    // 根节点使用安全区尺寸构造紧约束，确保 Scene 根与可见内容区域一致。
    static Constraints tight(Size size) {
        return Constraints{size.width, size.width, size.height, size.height};
    }
};

enum class SizeMode { Fixed, MatchParent, WrapContent };

struct Dimension {
    SizeMode mode = SizeMode::WrapContent;
    float value = 0.0F;

    static Dimension fixed(float value) { return Dimension{SizeMode::Fixed, value}; }
    static Dimension matchParent() { return Dimension{SizeMode::MatchParent, 0.0F}; }
    static Dimension wrapContent() { return Dimension{SizeMode::WrapContent, 0.0F}; }
};

struct LayoutParams {
    Dimension width = Dimension::wrapContent();
    Dimension height = Dimension::wrapContent();
    Insets margin;
    // 当前仅 Column 使用：正数子节点按比例分配扣除固定内容、间距后的剩余高度。
    float weight = 0.0F;
};

inline float clamp(float value, float minimum, float maximum) {
    return std::max(minimum, std::min(value, maximum));
}

} // namespace svk
