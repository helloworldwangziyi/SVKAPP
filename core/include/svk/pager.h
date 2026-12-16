#pragma once

namespace svk {

// 平台无关的分页状态机。调用方在 UI 线程按“按下 → 拖动 → 抬起/取消”的顺序输入，
// 并在每帧调用 advance()；页面几何和绘制仍由所属 View 或容器负责。
class PagerModel {
public:
    // pageCount 小于 1 时按单页处理，后续目标页始终夹取到有效范围。
    explicit PagerModel(int pageCount);

    // 逻辑目标页。animateTo/settle 立即更新，不等待视觉动画结束。
    int selectedPage() const { return selectedPage_; }
    // 连续视觉页位置，例如 0.5 表示第 0 页与第 1 页各显示一部分；容器据此计算子页几何。
    float progress() const { return progress_; }
    // 本次拖动开始时的 progress，用于限制单次手势的落页范围；仅在 beginDrag 后具有会话意义。
    float dragOrigin() const { return dragOrigin_; }
    // 是否仍需 advance 推进收束动画；手动 dragTo 本身不设置该状态。
    bool animating() const { return animating_; }

    // 新拖动会停止当前收束动画，并固定本次允许跨页计算的起始位置。
    void beginDrag();
    // 直接写入拖动产生的连续进度并夹取到合法页区间，不改变 selectedPage，也不启动动画。
    void dragTo(float progress);
    // predictedProgress 包含调用方按当前速度做出的外推；单次拖动最多落到起始页的相邻页。
    void settleFromDrag(float predictedProgress, double timeSeconds);
    // 取消拖动仍按当前位置收束到相邻页，不是无条件恢复 dragOrigin。
    void cancelDrag(double timeSeconds);
    // 按钮等直接导航入口可跨多页；page 越界时夹取，目标相同则不启动动画。
    void animateTo(int page, double timeSeconds);
    // 使用宿主秒时钟推进 180ms 收束动画；实际推进时返回 true，调用方应标记布局和绘制 dirty。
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
