#pragma once

#include <functional>

namespace svk {

// 保存一个纵向滚动偏移。尺寸和偏移均使用物理像素，所有接口在所属 Scene 的 UI 线程调用。
class ScrollModel {
public:
    float offset() const { return offset_; }
    float contentExtent() const { return contentExtent_; }
    float viewportExtent() const { return viewportExtent_; }
    float maxOffset() const;

    // 更新内容或视口尺寸时同步夹取已有偏移；只更新模型，由调用方标记 dirty。
    void setExtents(float contentExtent, float viewportExtent);
    void setOffset(float offset);
    // 返回本次实际消费的位移，边界外剩余量可继续交给外层滚动容器。
    float scrollBy(float delta);

private:
    float offset_ = 0.0F;
    float contentExtent_ = 0.0F;
    float viewportExtent_ = 0.0F;
};

// 指数衰减惯性。start() 后由宿主每帧调用 advance()，scrollBy 返回是否实际发生滚动。
// 非有限初速或时间会拒绝启动；advance 的时钟和物理参数须为有限值。
// 到边界、速度低于阈值或所属 Scene 调用 stop() 后停止，不自行请求平台帧。
class FlingModel {
public:
    bool active() const { return active_; }
    float velocity() const { return velocity_; }

    void start(float velocity, double timeSeconds);
    void stop();
    void advance(double timeSeconds, float decay, float minimumVelocity,
                 const std::function<bool(float)>& scrollBy);

private:
    bool active_ = false;
    float velocity_ = 0.0F;
    double lastTime_ = 0.0;
};

} // namespace svk
