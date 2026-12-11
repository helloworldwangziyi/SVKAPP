package com.svkapp.demo

import android.content.Context
import android.view.View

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

    fun requestFrame() {
        if (nativePointer != 0L) invalidate()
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
