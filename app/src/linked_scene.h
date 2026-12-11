#pragma once

#include "svk/scene.h"

#include <memory>

namespace svkapp {

class LinkedView;

// C 页独占根 View 及其联动状态。由 Navigator 管理 Scene 生命周期，以下接口只在 UI 线程调用。
class LinkedScene final : public svk::Scene {
public:
    // density 是逻辑像素到物理像素的比例，创建时传入。
    explicit LinkedScene(float density);
    ~LinkedScene() override;

    // 返回借用引用，根 View 在 Scene 析构前始终有效。
    svk::View& root() override;
    // 前台失活或离开此页时停止运动，保留选页和滚动位置。
    void onPause() override;
    // 每帧布局前更新动画，timeSeconds 使用与触摸事件相同的宿主时钟。
    void onFrame(double timeSeconds) override;
    // 主内容布局完成后向调用方的 Canvas 追加 Web 上方的滚动条和抽屉指令。
    void drawOverlay(svk::Canvas& canvas) const override;
    // 有动画或惯性待推进时返回 true，供宿主判断是否继续调度。
    bool needsFrame() const override;
    // 抽屉接管返回时返回 true 并启动关闭动画，返回 false 时由 Application 处理导航。
    bool handleBack() override;

    // 当前选中的目标页，从 0 开始计数。
    int selectedPage() const;
    // 画面所在页的位置，横拖和动画期间可以是小数。
    float pageProgress() const;
    // Header 已收缩的距离，单位为物理像素。
    float outerOffset() const;
    // 进入 C 页时仍在屏幕外的内容距离，向上拖动后逐渐减为 0。
    float entryRevealOffset() const;
    // 抽屉开合比例，0 为关闭，1 为完全打开。
    float drawerProgress() const;

private:
    std::unique_ptr<LinkedView> view_;
};

} // namespace svkapp
