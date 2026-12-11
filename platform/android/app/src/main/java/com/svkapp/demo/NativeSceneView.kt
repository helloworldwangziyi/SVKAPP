package com.svkapp.demo

import android.content.Context
import android.os.SystemClock
import android.view.MotionEvent
import android.view.View

class NativeSceneView(context: Context) : View(context) {
    private var nativePointer = 0L
    private val renderer = CanvasRenderer()
    private var destroyed = false
    private var activePointerId = MotionEvent.INVALID_POINTER_ID
    private var multiTouch = false
    private var insetLeft = 0
    private var insetTop = 0
    private var insetRight = 0
    private var insetBottom = 0

    init {
        isClickable = true
        isFocusable = true
        setOnApplyWindowInsetsListener { _, insets ->
            @Suppress("DEPRECATION")
            insetLeft = insets.systemWindowInsetLeft
            @Suppress("DEPRECATION")
            insetTop = insets.systemWindowInsetTop
            @Suppress("DEPRECATION")
            insetRight = insets.systemWindowInsetRight
            @Suppress("DEPRECATION")
            insetBottom = insets.systemWindowInsetBottom
            updateViewport()
            insets
        }
    }

    fun attachNative(pointer: Long) {
        nativePointer = pointer
        updateViewport()
    }

    fun requestFrame() {
        if (!destroyed) invalidate()
    }

    override fun onSizeChanged(width: Int, height: Int, oldWidth: Int, oldHeight: Int) {
        super.onSizeChanged(width, height, oldWidth, oldHeight)
        updateViewport()
    }

    private fun updateViewport() {
        if (destroyed || nativePointer == 0L || width <= 0 || height <= 0) return
        NativeBridge.nativeSetViewport(
            nativePointer,
            width.toFloat(),
            height.toFloat(),
            insetLeft.toFloat(),
            insetTop.toFloat(),
            insetRight.toFloat(),
            insetBottom.toFloat(),
        )
    }

    override fun onDraw(canvas: android.graphics.Canvas) {
        super.onDraw(canvas)
        if (destroyed || nativePointer == 0L) return
        renderer.begin(canvas)
        val needsFrame = try {
            NativeBridge.nativeRender(nativePointer, renderer, SystemClock.uptimeMillis() / 1000.0)
        } finally {
            renderer.end()
        }
        if (needsFrame) requestFrame()
    }

    override fun onTouchEvent(event: MotionEvent): Boolean {
        if (destroyed) return false
        val timeSeconds = event.eventTime / 1000.0
        when (event.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                parent?.requestDisallowInterceptTouchEvent(true)
                activePointerId = event.getPointerId(0)
                multiTouch = false
                sendTouch(0, activePointerId, event, timeSeconds)
            }
            MotionEvent.ACTION_POINTER_DOWN -> {
                if (!multiTouch && activePointerId != MotionEvent.INVALID_POINTER_ID) {
                    sendTouch(3, activePointerId, event, timeSeconds)
                }
                multiTouch = true
            }
            MotionEvent.ACTION_MOVE -> {
                if (!multiTouch && activePointerId != MotionEvent.INVALID_POINTER_ID) {
                    sendTouch(1, activePointerId, event, timeSeconds)
                }
            }
            MotionEvent.ACTION_UP -> {
                if (!multiTouch && activePointerId != MotionEvent.INVALID_POINTER_ID) {
                    sendTouch(2, activePointerId, event, timeSeconds)
                }
                activePointerId = MotionEvent.INVALID_POINTER_ID
                multiTouch = false
                performClick()
            }
            MotionEvent.ACTION_CANCEL -> {
                if (activePointerId != MotionEvent.INVALID_POINTER_ID) {
                    sendTouch(3, activePointerId, event, timeSeconds)
                }
                activePointerId = MotionEvent.INVALID_POINTER_ID
                multiTouch = false
            }
        }
        return true
    }

    private fun sendTouch(action: Int, pointerId: Int, event: MotionEvent, timeSeconds: Double) {
        val index = event.findPointerIndex(pointerId)
        val x = if (index >= 0) event.getX(index) else 0.0f
        val y = if (index >= 0) event.getY(index) else 0.0f
        NativeBridge.nativeTouch(nativePointer, action, pointerId, x, y, timeSeconds)
    }

    override fun performClick(): Boolean {
        super.performClick()
        return true
    }

    fun handleBack(): Boolean {
        return !destroyed && NativeBridge.nativeHandleBack(nativePointer)
    }

    fun onHostPause() {
        if (!destroyed) NativeBridge.nativeOnPause(nativePointer)
    }

    fun onHostResume() {
        if (!destroyed) {
            NativeBridge.nativeOnResume(nativePointer)
            requestFrame()
        }
    }

    fun destroy() {
        if (destroyed) return
        destroyed = true
        if (nativePointer != 0L) {
            NativeBridge.nativeDestroy(nativePointer)
            nativePointer = 0L
        }
    }
}
