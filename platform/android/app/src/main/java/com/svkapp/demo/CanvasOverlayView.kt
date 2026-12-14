package com.svkapp.demo

import android.content.Context
import android.view.View

// 位于系统 Web 层上方的透明自绘层，用于滚动条、遮罩和抽屉。
// 不接收独立输入，触摸仍由 SceneHostLayout 按同一份 core 几何统一分发。
class CanvasOverlayView(context: Context) : View(context) {
    private var nativePointer = 0L
    private val renderer = CanvasRenderer()

    init {
        isClickable = false
        isFocusable = false
    }

    fun attachNative(pointer: Long) {
        nativePointer = pointer
    }

    override fun onDraw(canvas: android.graphics.Canvas) {
        super.onDraw(canvas)
        if (nativePointer == 0L) return
        renderer.begin(canvas)
        try {
            NativeBridge.nativeRenderOverlay(nativePointer, renderer)
        } finally {
            renderer.end()
        }
    }

    fun destroy() {
        nativePointer = 0L
    }
}
