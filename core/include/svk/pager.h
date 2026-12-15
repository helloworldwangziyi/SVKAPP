#pragma once

namespace svk {

// 平台无关的分页状态机。调用方在 UI 线程按“按下 → 拖动 → 抬起/取消”的顺序输入，
// 并在每帧调用 advance()；页面几何和绘制仍由所属 View 或容器负责。
class PagerModel {
public:
    // pageCount 小于 1 时按单页处理，后续目标页始终夹取到有效范围。
    explicit PagerModel(int pageCount);

    int selectedPage() const { return selectedPage_; }
    float progress() const { return progress_; }
    float dragOrigin() const { return dragOrigin_; }
    bool animating() const { return animating_; }

    // 新拖动会停止当前收束动画，并固定本次允许跨页计算的起始位置。
    void beginDrag();
    void dragTo(float progress);
    // predictedProgress 包含调用方按当前速度做出的外推；单次拖动最多落到起始页的相邻页。
    void settleFromDrag(float predictedProgress, double timeSeconds);
    void cancelDrag(double timeSeconds);
    void animateTo(int page, double timeSeconds);
    // advance() 在实际推进过动画时返回 true，调用方应据此标记布局和绘制 dirty。
    bool advance(double timeSeconds);
    // 生命周期暂停时直接落到选中页，不继续消耗后续动画帧。
    void finishImmediately();

private:
    int adjacentPageForProgress(float progress) const;

    int pageCount_;
    int selectedPage_ = 0;
    float progress_ = 0.0F;
    float dragOrigin_ = 0.0F;
    float animationStart_ = 0.0F;
    double animationStartTime_ = 0.0;
    bool animating_ = false;
};

} // namespace svk
