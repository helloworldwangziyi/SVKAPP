package com.svkapp.demo

import android.content.Context
import android.os.SystemClock
import android.view.Choreographer
import android.view.MotionEvent
import android.widget.FrameLayout

class SceneHostLayout(context: Context) : FrameLayout(context) {
    private val sceneView = NativeSceneView(context)
    private val webLayer = FrameLayout(context)
    private val overlayView = CanvasOverlayView(context)
    private val webComponents = WebComponentHost(webLayer)
    private val choreographer = Choreographer.getInstance()
    private var nativePointer = 0L
    private var running = false
    private var frameScheduled = false
    private val frameCallback = Choreographer.FrameCallback {
        frameScheduled = false
        if (running && nativePointer != 0L) {
            // 在系统布局与绘制之前准备快照和 Web 的几何，两个 Canvas 随后读取同一帧。
            val needsFrame = NativeBridge.nativePrepareFrame(nativePointer, SystemClock.uptimeMillis() / 1000.0)
            sceneView.invalidate()
            overlayView.invalidate()
            if (needsFrame) requestFrame()
        }
    }

    init {
        addView(sceneView, LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT))
        addView(webLayer, LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT))
        addView(overlayView, LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT))
        nativePointer = NativeBridge.nativeCreate(this, resources.displayMetrics.density)
        sceneView.attachNative(nativePointer)
        overlayView.attachNative(nativePointer)
    }

    // 手势起于固定的全屏宿主，Web 的裁剪和位移不会改变事件坐标或接收者。
    override fun onInterceptTouchEvent(event: MotionEvent): Boolean = true

    override fun onTouchEvent(event: MotionEvent): Boolean = sceneView.dispatchTouchEvent(event)

    fun requestFrame() {
        if (running && !frameScheduled) {
            frameScheduled = true
            choreographer.postFrameCallback(frameCallback)
        }
    }

    fun beginWebFrame(routeId: Long) = webComponents.beginFrame(routeId)

    fun syncWebView(
        viewId: Long,
        left: Float,
        top: Float,
        width: Float,
        height: Float,
        clipLeft: Float,
        clipTop: Float,
        clipRight: Float,
        clipBottom: Float,
        html: String,
        scrollY: Float,
        background: Int,
        url: String,
    ) = webComponents.sync(
        viewId, left, top, width, height, clipLeft, clipTop, clipRight, clipBottom, html, scrollY, background, url,
    )

    fun endWebFrame() = webComponents.endFrame()

    fun handleBack(): Boolean = sceneView.handleBack()

    fun onHostPause() {
        stopFrames()
        webComponents.pause()
        sceneView.onHostPause()
    }

    fun onHostResume() {
        running = true
        webComponents.resume()
        sceneView.onHostResume()
        requestFrame()
    }

    fun destroy() {
        stopFrames()
        webComponents.destroy()
        overlayView.destroy()
        sceneView.destroy()
        nativePointer = 0L
    }

    private fun stopFrames() {
        running = false
        choreographer.removeFrameCallback(frameCallback)
        frameScheduled = false
    }
}
