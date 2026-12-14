package com.svkapp.demo

object NativeBridge {
    init {
        System.loadLibrary("svkapp")
    }

    @JvmStatic external fun nativeCreate(host: SceneHostLayout, density: Float): Long
    @JvmStatic external fun nativeDestroy(pointer: Long)
    @JvmStatic external fun nativeSetViewport(pointer: Long, width: Float, height: Float, left: Float, top: Float, right: Float, bottom: Float)
    @JvmStatic external fun nativeTouch(pointer: Long, action: Int, pointerId: Int, x: Float, y: Float, timeSeconds: Double): Boolean
    @JvmStatic external fun nativeWebTouch(
        pointer: Long, action: Int, pointerId: Int, x: Float, y: Float, timeSeconds: Double, hit: Int,
    ): Int
    @JvmStatic external fun nativeWebInputScript(): String
    @JvmStatic external fun nativeSetWebDocumentHeight(pointer: Long, viewId: Long, height: Float): Boolean
    @JvmStatic external fun nativeHandleBack(pointer: Long): Boolean
    const val NEEDS_FRAME = 1
    const val REDRAW_SCENE = 2
    @JvmStatic external fun nativePrepareFrame(pointer: Long, timeSeconds: Double): Int
    @JvmStatic external fun nativeRender(pointer: Long, renderer: CanvasRenderer): Boolean
    @JvmStatic external fun nativeRenderOverlay(pointer: Long, renderer: CanvasRenderer): Boolean
    @JvmStatic external fun nativeOnPause(pointer: Long)
    @JvmStatic external fun nativeOnResume(pointer: Long)
}
