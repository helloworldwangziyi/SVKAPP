package com.svkapp.demo

object NativeBridge {
    init {
        System.loadLibrary("svkapp")
    }

    @JvmStatic external fun nativeCreate(host: SceneHostLayout, density: Float): Long
    @JvmStatic external fun nativeDestroy(pointer: Long)
    @JvmStatic external fun nativeSetViewport(pointer: Long, width: Float, height: Float, left: Float, top: Float, right: Float, bottom: Float)
    @JvmStatic external fun nativeTouch(pointer: Long, action: Int, pointerId: Int, x: Float, y: Float, timeSeconds: Double): Boolean
    @JvmStatic external fun nativeHandleBack(pointer: Long): Boolean
    @JvmStatic external fun nativePrepareFrame(pointer: Long, timeSeconds: Double): Boolean
    @JvmStatic external fun nativeRender(pointer: Long, renderer: CanvasRenderer): Boolean
    @JvmStatic external fun nativeRenderOverlay(pointer: Long, renderer: CanvasRenderer): Boolean
    @JvmStatic external fun nativeOnPause(pointer: Long)
    @JvmStatic external fun nativeOnResume(pointer: Long)
}
