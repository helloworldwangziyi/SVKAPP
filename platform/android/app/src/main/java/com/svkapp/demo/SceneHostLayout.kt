package com.svkapp.demo

import android.content.Context
import android.widget.FrameLayout

class SceneHostLayout(context: Context) : FrameLayout(context) {
    private val sceneView = NativeSceneView(context)
    private val overlayView = CanvasOverlayView(context)
    private val webComponents = WebComponentHost(this, sceneView)

    init {
        addView(sceneView, LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT))
        addView(overlayView, LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.MATCH_PARENT))
        val pointer = NativeBridge.nativeCreate(this, resources.displayMetrics.density)
        sceneView.attachNative(pointer)
        overlayView.attachNative(pointer)
    }

    fun requestFrame() {
        sceneView.requestFrame()
        overlayView.requestFrame()
    }

    fun syncWebView(
        routeId: Long,
        viewId: Long,
        left: Float,
        top: Float,
        right: Float,
        bottom: Float,
        clipLeft: Float,
        clipTop: Float,
        clipRight: Float,
        clipBottom: Float,
        html: String,
        scrollY: Float,
    ) {
        webComponents.sync(
            routeId, viewId, left, top, right, bottom,
            clipLeft, clipTop, clipRight, clipBottom, html, scrollY,
        )
    }

    fun hideWebView(routeId: Long) = webComponents.hide(routeId)

    fun handleBack(): Boolean = sceneView.handleBack()

    fun onHostPause() {
        webComponents.pause()
        sceneView.onHostPause()
    }

    fun onHostResume() {
        webComponents.resume()
        sceneView.onHostResume()
    }

    fun destroy() {
        webComponents.destroy()
        overlayView.destroy()
        sceneView.destroy()
    }
}
