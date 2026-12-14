package com.svkapp.demo

// JNI 的唯一 Kotlin 入口。除 Web 的 JavascriptInterface 外，其余调用都限定在宿主 UI 线程。
// pointer 由 nativeCreate 返回，SceneHostLayout 负责在 nativeDestroy 后清零并停止所有后续调用。
object NativeBridge {
    init {
        System.loadLibrary("svkapp")
    }

    // 创建/销毁拥有 Application 的 AndroidHost；destroy 是最终生命周期边界。
    @JvmStatic external fun nativeCreate(host: SceneHostLayout, density: Float): Long
    @JvmStatic external fun nativeDestroy(pointer: Long)

    // 几何、坐标和时间均使用 core 约定的物理像素与宿主秒时钟。
    @JvmStatic external fun nativeSetViewport(pointer: Long, width: Float, height: Float, left: Float, top: Float, right: Float, bottom: Float)
    @JvmStatic external fun nativeTouch(pointer: Long, action: Int, pointerId: Int, x: Float, y: Float, timeSeconds: Double): Boolean
    @JvmStatic external fun nativeWebTouch(
        pointer: Long, action: Int, pointerId: Int, x: Float, y: Float, timeSeconds: Double, hit: Int,
    ): Int
    @JvmStatic external fun nativeWebInputScript(): String
    @JvmStatic external fun nativeSetWebDocumentHeight(pointer: Long, routeId: Long, viewId: Long, height: Float): Boolean
    @JvmStatic external fun nativeWebViewsPrepared(pointer: Long, routeId: Long): Boolean
    // false 表示 core 未消费返回，由 Activity 执行系统默认行为。
    @JvmStatic external fun nativeHandleBack(pointer: Long): Boolean

    // nativePrepareFrame 推进 core 并生成快照；nativeRender 仅在之后的系统 onDraw 中执行命令。
    const val NEEDS_FRAME = 1
    const val REDRAW_SCENE = 2
    @JvmStatic external fun nativePrepareFrame(pointer: Long, timeSeconds: Double): Int
    @JvmStatic external fun nativeRender(pointer: Long, renderer: CanvasRenderer): Boolean
    @JvmStatic external fun nativeRenderOverlay(pointer: Long, renderer: CanvasRenderer): Boolean
    @JvmStatic external fun nativeOnPause(pointer: Long)
    @JvmStatic external fun nativeOnResume(pointer: Long)
}
